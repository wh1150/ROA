#include "Player/TerPlayerController.h"

#include "Character/TerCharacter.h"
#include "CommonInputModeTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Input/CommonUIActionRouterBase.h"
#include "Player/Abilities/TerGameplayAbility_Rest.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Player/Combat/TerPlayerCombatStateComponent.h"
#include "Player/Component/TerPlayerDebugComponent.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/Tutorial/TerTutorialComponent.h"
#include "Player/TerPlayerState.h"
#include "TerLogChannels.h"
#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerMainMenuWidget.h"
#include "UI/FrontEnd/TerPauseMenuWidget.h"
#include "UI/Rest/TerRestMenuWidget.h"
#include "UI/Skill/TerSkillScreenWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

#define LOCTEXT_NAMESPACE "Ter.MenuAccess"

namespace TerPlayerController_MenuPrivate
{
	FGameplayTag GetMenuScreenExtension(FGameplayTag Screen, FGameplayTag& OutFeature)
	{
		if (Screen == TerMenuAccessTags::Screen_Inventory)
		{
			OutFeature = TerMenuAccessTags::Feature_Inventory;
			return UITags::UI_Extension_Menu_Inventory;
		}

		if (Screen == TerMenuAccessTags::Screen_SkillTree)
		{
			OutFeature = TerMenuAccessTags::Feature_SkillTree;
			return UITags::UI_Extension_Menu_Skill;
		}

		return FGameplayTag();
	}

	bool IsPlayerInCombat(const APawn* Pawn)
	{
		const ATerCharacter* Character = Cast<ATerCharacter>(Pawn);
		const UTerPlayerCombatStateComponent* CombatState =
			Character ? Character->GetPlayerCombatStateComponent() : nullptr;
		return CombatState && CombatState->IsInCombat();
	}

	bool BlockMenuScreen(FText* OutBlockedReason, const FText& Reason)
	{
		if (OutBlockedReason)
		{
			*OutBlockedReason = Reason;
		}
		return false;
	}

	void RemoveMenuScreen(UTerUIManagerSubsystem& Manager, ULocalPlayer& LocalPlayer,
		FGameplayTag Extension, UTerUIActivatableWidget& Widget)
	{
		if (Manager.FindActiveExtensionWidgetForPlayer(&LocalPlayer, Extension, true) == &Widget)
		{
			Manager.ForgetExtensionWidget(&Widget);
			Manager.RemoveWidgetForPlayer(&LocalPlayer, UITags::UI_Layer_Menu, &Widget);
		}
	}

	void RemoveRestMenuChild(UTerUIManagerSubsystem& Manager, ULocalPlayer& LocalPlayer,
		FGameplayTag Extension, UTerUIActivatableWidget& Widget, bool bPendingActivation)
	{
		if (!bPendingActivation || Widget.IsActivated())
		{
			RemoveMenuScreen(Manager, LocalPlayer, Extension, Widget);
			return;
		}
		if (Manager.FindActiveExtensionWidgetForPlayer(&LocalPlayer, Extension, true) != &Widget)
		{
			return;
		}

		// Removing a pending push can cancel the switch without reactivating the outgoing Rest screen.
		const TWeakObjectPtr<UTerUIManagerSubsystem> WeakManager(&Manager);
		const TWeakObjectPtr<ULocalPlayer> WeakPlayer(&LocalPlayer);
		const TWeakPtr<SWidget> PendingSlateWidget = Widget.GetCachedWidget();
		const TSharedRef<FDelegateHandle> CloseHandle = MakeShared<FDelegateHandle>();
		*CloseHandle = Widget.OnActivated().AddWeakLambda(&Widget,
			[WeakManager, WeakPlayer, PendingSlateWidget, Extension, WidgetPtr = &Widget, CloseHandle]()
			{
				UTerUIActivatableWidget* ActivatedWidget = WidgetPtr;
				UTerUIManagerSubsystem* DeferredManager = WeakManager.Get();
				ULocalPlayer* DeferredPlayer = WeakPlayer.Get();
				const TSharedPtr<SWidget> OriginalSlateWidget = PendingSlateWidget.Pin();
				const FGameplayTag DeferredExtension = Extension;
				ActivatedWidget->OnActivated().Remove(*CloseHandle);

				if (DeferredManager && DeferredPlayer && OriginalSlateWidget
					&& OriginalSlateWidget == ActivatedWidget->GetCachedWidget())
				{
					RemoveMenuScreen(*DeferredManager, *DeferredPlayer, DeferredExtension, *ActivatedWidget);
				}
			});
	}
}

bool ATerPlayerController::CanOpenMenuScreen(
	FGameplayTag Screen, ETerMenuOpenSource Source, FText* OutBlockedReason) const
{
	using namespace TerPlayerController_MenuPrivate;

	if (OutBlockedReason)
	{
		*OutBlockedReason = FText::GetEmpty();
	}

	FGameplayTag Feature;
	if (!GetMenuScreenExtension(Screen, Feature).IsValid())
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("UnknownScreen", "지원하지 않는 메뉴입니다."));
	}

	const ATerPlayerState* TerPlayerState = GetPlayerState<ATerPlayerState>();
	const UTerFeatureAccessComponent* FeatureAccess =
		TerPlayerState ? TerPlayerState->FindComponentByClass<UTerFeatureAccessComponent>() : nullptr;
	if (!IsLocalController() || !GetLocalPlayer() || !FeatureAccess)
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("PlayerNotReady", "플레이어가 준비되지 않았습니다."));
	}

	if (IsLeaveGamePending())
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("LeavingGame", "게임을 종료하는 중입니다."));
	}

	// --- 디버그 스위치는 잠금·전투만 건너뛴다. 진행 중인 가이드는 화면을 쥐고 있으므로 그대로 막는다.
	const bool bBypassAccess = UTerPlayerDebugComponent::IsMenuAccessBypassed(GetPawn());
	if (!bBypassAccess && FeatureAccess->IsFeatureLocked(Feature))
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("FeatureLocked", "아직 잠겨 있습니다."));
	}
	const UTerTutorialComponent* Tutorial = TerPlayerState->FindComponentByClass<UTerTutorialComponent>();
	if (Source != ETerMenuOpenSource::Event && Tutorial && !Tutorial->CanCloseScreen())
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("GuideActive", "안내가 진행 중입니다."));
	}

	if (!bBypassAccess && Source != ETerMenuOpenSource::Event && IsPlayerInCombat(GetPawn()))
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("InCombat", "전투 중에는 열 수 없습니다."));
	}

	return true;
}

UTerUIActivatableWidget* ATerPlayerController::FindMenuScreenWidget(FGameplayTag Screen) const
{
	FGameplayTag Feature;
	const FGameplayTag Extension = TerPlayerController_MenuPrivate::GetMenuScreenExtension(Screen, Feature);
	const UGameInstance* GameInstance = GetGameInstance();
	const UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	return Extension.IsValid() && Manager && LocalPlayer
		? Manager->FindActiveExtensionWidgetForPlayer(LocalPlayer, Extension, true)
		: nullptr;
}

bool ATerPlayerController::CanLearnSkills() const
{
	return IsRestMenuOpen() || UTerPlayerDebugComponent::IsMenuAccessBypassed(GetPawn());
}

bool ATerPlayerController::TryOpenMenuScreen(
	FGameplayTag Screen, ETerMenuOpenSource Source, FText* OutBlockedReason)
{
	return TryOpenMenuScreenInternal(Screen, Source, Source == ETerMenuOpenSource::RestMenu, OutBlockedReason);
}

bool ATerPlayerController::TryOpenTutorialRestSkillTree(FText* OutBlockedReason)
{
	// The tutorial uses Event access rules. The active rest session still owns the screen.
	return TryOpenMenuScreenInternal(
		TerMenuAccessTags::Screen_SkillTree, ETerMenuOpenSource::Event, true, OutBlockedReason);
}

bool ATerPlayerController::TryOpenMenuScreenInternal(
	FGameplayTag Screen, ETerMenuOpenSource Source, bool bFromRestMenu, FText* OutBlockedReason)
{
	using namespace TerPlayerController_MenuPrivate;

	if (!CanOpenMenuScreen(Screen, Source, OutBlockedReason))
	{
		return false;
	}

	const TWeakObjectPtr<UTerGameplayAbility_Rest> OpeningRestSession = RestMenuSession;
	if (bFromRestMenu && (!IsRestMenuOpen() || !RestMenu.IsValid()
		|| IsTransitionInputBlocked()))
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("RestMenuUnavailable", "휴식 메뉴가 준비되지 않았습니다."));
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UGameInstance* GameInstance = GetGameInstance();
	UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!Manager || !Manager->IsPolicyInitializedForPlayer(LocalPlayer))
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("UINotReady", "UI가 준비되지 않았습니다."));
	}

	FGameplayTag Feature;
	const FGameplayTag Extension = GetMenuScreenExtension(Screen, Feature);
	if (bFromRestMenu)
	{
		const UTerSkillScreenWidget* ExistingSkill = Cast<UTerSkillScreenWidget>(RestMenuChild.Get());
		if (Screen == TerMenuAccessTags::Screen_SkillTree && RestMenuChildExtension == Extension
			&& IsValid(ExistingSkill) && !ExistingSkill->IsClosing()
			&& Manager->IsWidgetInLayerForPlayer(LocalPlayer, UITags::UI_Layer_Menu, ExistingSkill))
		{
			if (Source == ETerMenuOpenSource::Event)
			{
				CombatRestrictedMenuScreens.Remove(Extension);
			}
			return true;
		}
		if (!RestMenu->IsActivated() || RestMenuChild.IsValid())
		{
			return BlockMenuScreen(OutBlockedReason, LOCTEXT("RestMenuUnavailable", "휴식 메뉴가 준비되지 않았습니다."));
		}
	}

	if (Source == ETerMenuOpenSource::PauseMenu)
	{
		if (UTerPauseMenuWidget* Menu = Cast<UTerPauseMenuWidget>(
			Manager->FindActiveExtensionWidgetForPlayer(LocalPlayer, UITags::UI_Extension_Menu_Pause, true)))
		{
			Menu->CloseMenu();
			if (!CanOpenMenuScreen(Screen, Source, OutBlockedReason))
			{
				return false;
			}
		}
	}

	if (UTerUIActivatableWidget* Existing = Manager->FindActiveExtensionWidgetForPlayer(
		LocalPlayer, Extension, true))
	{
		if (Manager->IsWidgetInLayerForPlayer(LocalPlayer, UITags::UI_Layer_Menu, Existing))
		{
			if (Source == ETerMenuOpenSource::Event)
			{
				const UTerSkillScreenWidget* Skill = Cast<UTerSkillScreenWidget>(Existing);
				if (Skill && Skill->IsClosing())
				{
					return BlockMenuScreen(OutBlockedReason, LOCTEXT("ScreenClosing", "메뉴가 닫히고 있습니다."));
				}
			}

			if (!Existing->IsActivated() || (bFromRestMenu && Source == ETerMenuOpenSource::Event))
			{
				return BlockMenuScreen(OutBlockedReason, LOCTEXT("ScreenCovered", "이미 다른 메뉴 뒤에 열려 있습니다."));
			}

			if (Source == ETerMenuOpenSource::Event)
			{
				CombatRestrictedMenuScreens.Remove(Extension);
			}
			if (Screen == TerMenuAccessTags::Screen_Inventory && PendingInventoryEntrySlot.IsValid()
				&& PendingInventoryEntryScreen.IsExplicitlyNull())
			{
				UTerInventoryScreen* Inventory = Cast<UTerInventoryScreen>(Existing);
				if (!Inventory)
				{
					return BlockMenuScreen(OutBlockedReason, LOCTEXT("InventoryEntryUnsupported", "인벤토리 초기 위치를 적용할 수 없습니다."));
				}
				Inventory->BindTutorialInventoryEntry();
				PendingInventoryEntryScreen = Inventory;
				if (Inventory->bModuleNavigationReady)
				{
					Inventory->StartPlayerPresentation();
				}
			}
			return true;
		}

		Manager->ForgetExtensionWidget(Existing);
	}

	UTerUIActivatableWidget* Widget = Manager->PushExtensionWidgetForPlayer(
		LocalPlayer, UITags::UI_Layer_Menu, Extension);
	if (!Widget)
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("ScreenUnavailable", "메뉴를 열 수 없습니다."));
	}

	if (bFromRestMenu && (RestMenuSession != OpeningRestSession || !IsRestMenuOpen()))
	{
		RemoveRestMenuChild(*Manager, *LocalPlayer, Extension, *Widget, !Widget->IsActivated());
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("RestEnded", "휴식이 종료되었습니다."));
	}

	if (Source == ETerMenuOpenSource::Event)
	{
		CombatRestrictedMenuScreens.Remove(Extension);
	}
	else if (!UTerPlayerDebugComponent::IsMenuAccessBypassed(GetPawn()))
	{
		// Push can run activation callbacks before the new widget is tracked.
		if (IsPlayerInCombat(GetPawn()))
		{
			RemoveRestMenuChild(*Manager, *LocalPlayer, Extension, *Widget, bFromRestMenu && !Widget->IsActivated());
			return BlockMenuScreen(OutBlockedReason, LOCTEXT("InCombat", "전투 중에는 열 수 없습니다."));
		}

		CombatRestrictedMenuScreens.Add(Extension, Widget);
	}

	if (bFromRestMenu)
	{
		RestMenuChild = Widget;
		RestMenuChildExtension = Extension;
		if (!Widget->IsActivated())
		{
			RestMenuChildActivationHandle = Widget->OnActivated().AddWeakLambda(this, [this, Widget]()
			{
				if (RestMenuChild.Get() == Widget)
				{
					const FDelegateHandle ActivatedHandle = RestMenuChildActivationHandle;
					RestMenuChildActivationHandle.Reset();
					Widget->OnActivated().Remove(ActivatedHandle);
				}
			});
		}
	}

	if (Screen == TerMenuAccessTags::Screen_Inventory && PendingInventoryEntrySlot.IsValid())
	{
		UTerInventoryScreen* Inventory = Cast<UTerInventoryScreen>(Widget);
		if (IsValid(Inventory) && Manager->IsWidgetInLayerForPlayer(LocalPlayer, UITags::UI_Layer_Menu, Inventory))
		{
			Inventory->BindTutorialInventoryEntry();
			PendingInventoryEntryScreen = Inventory;
		}
		else
		{
			SetPendingInventoryEntrySlot(FGameplayTag());
			return BlockMenuScreen(OutBlockedReason, LOCTEXT("InventoryEntryUnavailable", "인벤토리 초기 위치를 적용할 수 없습니다."));
		}
	}

	return true;
}

bool ATerPlayerController::IsRestMenuOpen() const
{
	if (!RestMenuSession.IsValid())
	{
		return false;
	}

	const UTerRestMenuWidget* Menu = RestMenu.Get();
	if (Menu && Menu->IsActivated())
	{
		return true;
	}

	const UGameInstance* GameInstance = GetGameInstance();
	const UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	return Manager && (Manager->IsWidgetInLayerForPlayer(LocalPlayer, UITags::UI_Layer_Menu, Menu)
		|| Manager->IsWidgetInLayerForPlayer(LocalPlayer, UITags::UI_Layer_Menu, RestMenuChild.Get()));
}

void ATerPlayerController::HandleRestPresentation(FGameplayTag, const FTerRestPresentationMessage& Message)
{
	if (!Message.Session || Message.Character != GetPawn() || Message.PlayerState != GetPlayerState<ATerPlayerState>())
	{
		return;
	}

	if (Message.Event == ETerRestPresentationEvent::RestStarted)
	{
		AudioRestSession = Message.Session.Get();
		UpdateGameplayAudio();
	}
	else if (Message.Event == ETerRestPresentationEvent::RestEnded && AudioRestSession.Get() == Message.Session.Get())
	{
		AudioRestSession.Reset();
		UpdateGameplayAudio();
	}

	if (Message.Event != ETerRestPresentationEvent::MenuReady)
	{
		if (RestMenuSession.Get() == Message.Session && (Message.Event == ETerRestPresentationEvent::RiseStarted
			|| Message.Event == ETerRestPresentationEvent::RestEnded || Message.Event == ETerRestPresentationEvent::Aborted))
		{
			CloseRestMenu();
		}
		return;
	}

	if (RestMenuSession.Get() == Message.Session)
	{
		return;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UGameInstance* GameInstance = GetGameInstance();
	UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!LocalPlayer || !Manager)
	{
		return;
	}

	CloseRestMenu();
	RestMenuSession = Message.Session;
	UTerUIActivatableWidget* Widget = Manager->PushExtensionWidgetForPlayer(
		LocalPlayer, UITags::UI_Layer_Menu, UITags::UI_Extension_Menu_Rest);
	if (RestMenuSession.Get() == Message.Session)
	{
		RestMenu = Cast<UTerRestMenuWidget>(Widget);
		if (RestMenu.IsValid())
		{
			// A synchronous activation can happen before the menu is tracked.
			if (RestMenu->IsActivated())
			{
				HandleRestMenuActivated(RestMenu.Get());
			}

			return;
		}
		RestMenuSession.Reset();
	}

	// Activation can end the rest session before Push returns.
	if (Widget)
	{
		Manager->ForgetExtensionWidget(Widget);
		Manager->RemoveWidgetForPlayer(LocalPlayer, UITags::UI_Layer_Menu, Widget);
	}
}

void ATerPlayerController::HandleRestMenuBack()
{
	if (!IsRestMenuOpen() || IsTransitionInputBlocked())
	{
		return;
	}
	UTerUIActivatableWidget* Widget = RestMenuChild.Get();
	if (!Widget || !Widget->IsActivated())
	{
		Widget = RestMenu.Get();
	}
	if (!Widget || !Widget->IsActivated())
	{
		return;
	}

	const UCommonUIActionRouterBase* Router = UCommonUIActionRouterBase::Get(*Widget);
	if (Router && Router->GetLeafmostActivatableWidget() && !Router->IsWidgetInActiveRoot(Widget))
	{
		UE_LOG(LogTer, Verbose, TEXT("Rest Back ignored because %s is outside the active UI root."), *GetNameSafe(Widget));
		return;
	}

	if (UTerInventoryScreen* Inventory = Cast<UTerInventoryScreen>(Widget))
	{
		Inventory->RequestInventoryBack();
	}
	else if (UTerSkillScreenWidget* Skill = Cast<UTerSkillScreenWidget>(Widget))
	{
		Skill->RequestSkillBack();
	}
	else if (Widget == RestMenu.Get())
	{
		const ATerPlayerState* State = GetPlayerState<ATerPlayerState>();
		const UTerTutorialComponent* Tutorial = State ? State->FindComponentByClass<UTerTutorialComponent>() : nullptr;
		if (Tutorial && !Tutorial->CanCloseScreen())
		{
			return;
		}

		UTerGameplayAbility_Rest::ConsumeExitInput(Cast<ATerCharacter>(GetPawn()), true);
	}
}

FSimpleMulticastDelegate& ATerPlayerController::OnRestMenuActivated()
{
	return RestMenuActivated;
}

void ATerPlayerController::HandleRestMenuActivated(const UTerRestMenuWidget* Widget)
{
	if (RestMenu.Get() == Widget)
	{
		ResetRestMenuChild();
		RestMenuActivated.Broadcast();
	}
}

void ATerPlayerController::ResetRestMenuChild()
{
	if (UTerUIActivatableWidget* Child = RestMenuChild.Get(); Child && RestMenuChildActivationHandle.IsValid())
	{
		Child->OnActivated().Remove(RestMenuChildActivationHandle);
	}
	RestMenuChildActivationHandle.Reset();

	const TWeakObjectPtr<UTerUIActivatableWidget>* Restricted = CombatRestrictedMenuScreens.Find(RestMenuChildExtension);
	if (Restricted && *Restricted == RestMenuChild)
	{
		CombatRestrictedMenuScreens.Remove(RestMenuChildExtension);
	}
	RestMenuChild.Reset();
	RestMenuChildExtension = FGameplayTag();
}

void ATerPlayerController::ResetRestMenuTracking()
{
	RestMenu.Reset();
	RestMenuSession.Reset();
	ResetRestMenuChild();
}

void ATerPlayerController::CloseRestMenu()
{
	UTerRestMenuWidget* Menu = RestMenu.Get();
	UTerUIActivatableWidget* Child = RestMenuChild.Get();
	const FGameplayTag ChildExtension = RestMenuChildExtension;
	const bool bChildPendingActivation = RestMenuChildActivationHandle.IsValid();
	ResetRestMenuTracking();

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UGameInstance* GameInstance = GetGameInstance();
	UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!LocalPlayer || !Manager)
	{
		return;
	}

	// Remove the covered menu first so closing its child cannot reactivate it.
	if (Menu)
	{
		Manager->ForgetExtensionWidget(Menu);
		Manager->RemoveWidgetForPlayer(LocalPlayer, UITags::UI_Layer_Menu, Menu);
	}
	if (Child)
	{
		TerPlayerController_MenuPrivate::RemoveRestMenuChild(
			*Manager, *LocalPlayer, ChildExtension, *Child, bChildPendingActivation);
	}
}

void ATerPlayerController::HandleMenuCombatState(FGameplayTag Channel, const FTerCombatStateMessage& Message)
{
	if (!GetPawn() || Message.Instigator != GetPawn())
	{
		return;
	}

	UpdateGameplayAudio();
	if (!Message.bInCombat || CombatRestrictedMenuScreens.IsEmpty())
	{
		return;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UGameInstance* GameInstance = GetGameInstance();
	UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!Manager || !LocalPlayer)
	{
		return;
	}

	const auto ScreensToClose = MoveTemp(CombatRestrictedMenuScreens);
	CombatRestrictedMenuScreens.Reset();
	for (const auto& Pair : ScreensToClose)
	{
		UTerUIActivatableWidget* Widget = Pair.Value.Get();
		if (Widget)
		{
			const bool bChildPendingActivation = RestMenuChild.Get() == Widget && RestMenuChildActivationHandle.IsValid();
			TerPlayerController_MenuPrivate::RemoveRestMenuChild(
				*Manager, *LocalPlayer, Pair.Key, *Widget, bChildPendingActivation);
		}
	}
}

void ATerPlayerController::BeginGameplayAudio()
{
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UGameInstance* Instance = GetGameInstance();
	UTerUIManagerSubsystem* Manager = Instance ? Instance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!LocalPlayer || !LocalPlayer->IsPrimaryPlayer() || !Manager)
	{
		return;
	}

	AudioRootLayoutAddedHandle = Manager->OnRootLayoutAdded().AddUObject(this, &ThisClass::ObserveMenuAudioLayer);
	ObserveMenuAudioLayer(LocalPlayer);
}

void ATerPlayerController::EndGameplayAudio()
{
	if (!AudioRootLayoutAddedHandle.IsValid())
	{
		return;
	}

	if (UGameInstance* Instance = GetGameInstance())
	{
		if (UTerUIManagerSubsystem* Manager = Instance->GetSubsystem<UTerUIManagerSubsystem>())
		{
			Manager->OnRootLayoutAdded().Remove(AudioRootLayoutAddedHandle);
		}
	}
	AudioRootLayoutAddedHandle.Reset();
	if (UCommonActivatableWidgetContainerBase* Layer = AudioMenuLayer.Get())
	{
		Layer->OnDisplayedWidgetChanged().Remove(AudioMenuChangedHandle);
	}
	AudioMenuChangedHandle.Reset();
	AudioMenuLayer.Reset();
	AudioRestSession.Reset();

	if (UWorld* World = GetWorld())
	{
		if (UTerAudioSettingsSubsystem* Audio = World->GetSubsystem<UTerAudioSettingsSubsystem>())
		{
			Audio->SetGameplayAudioState(false, false);
		}
	}
}

void ATerPlayerController::ObserveMenuAudioLayer(ULocalPlayer* LocalPlayer)
{
	if (LocalPlayer != GetLocalPlayer())
	{
		return;
	}

	UGameInstance* Instance = GetGameInstance();
	UTerUIManagerSubsystem* Manager = Instance ? Instance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	UCommonActivatableWidgetContainerBase* Layer = Manager
		? Manager->GetLayerForPlayer(LocalPlayer, UITags::UI_Layer_Menu)
		: nullptr;
	if (Layer != AudioMenuLayer.Get())
	{
		if (UCommonActivatableWidgetContainerBase* Previous = AudioMenuLayer.Get())
		{
			Previous->OnDisplayedWidgetChanged().Remove(AudioMenuChangedHandle);
		}
		AudioMenuChangedHandle.Reset();
		AudioMenuLayer = Layer;
		if (Layer)
		{
			AudioMenuChangedHandle = Layer->OnDisplayedWidgetChanged().AddUObject(this, &ThisClass::OnAudioMenuWidgetChanged);
		}
	}

	UpdateGameplayAudio();
}

void ATerPlayerController::OnAudioMenuWidgetChanged(UCommonActivatableWidget*)
{
	UpdateGameplayAudio();
}

void ATerPlayerController::UpdateGameplayAudio()
{
	UWorld* World = GetWorld();
	if (!AudioRootLayoutAddedHandle.IsValid() || !World || World->bIsTearingDown)
	{
		return;
	}

	UTerAudioSettingsSubsystem* Audio = World->GetSubsystem<UTerAudioSettingsSubsystem>();
	if (!Audio)
	{
		return;
	}

	const UCommonActivatableWidgetContainerBase* Layer = AudioMenuLayer.Get();
	const bool bTitleMenuOpen = Layer && Layer->GetWidgetList().ContainsByPredicate(
		[](const UCommonActivatableWidget* Widget)
		{
			return Widget && Widget->IsA<UTerMainMenuWidget>();
		});
	const UCommonActivatableWidget* ActiveWidget = Layer ? Layer->GetActiveWidget() : nullptr;
	bool bGameplayMenuOpen = false;
	if (Layer && ActiveWidget && ActiveWidget->IsActivated() && Layer->GetWidgetList().Contains(ActiveWidget))
	{
		// The gameplay experience also keeps a game-input front-end host in this stack.
		const TOptional<FUIInputConfig> MenuInputConfig = ActiveWidget->GetDesiredInputConfig();
		bGameplayMenuOpen = MenuInputConfig.IsSet() && MenuInputConfig->GetInputMode() == ECommonInputMode::Menu;
	}
	const UTerGameplayAbility_Rest* RestSession = AudioRestSession.Get();
	const bool bRestActive = RestSession && RestSession->IsActive();

	const bool bGameplay = Cast<ATerCharacter>(GetPawn()) && !bTitleMenuOpen;
	const bool bAttenuateMusic = bGameplay && !TerPlayerController_MenuPrivate::IsPlayerInCombat(GetPawn());
	const bool bFilterWorldAudio = bGameplay && (bRestActive || bGameplayMenuOpen);
	Audio->SetGameplayAudioState(bAttenuateMusic, bFilterWorldAudio, bGameplay && bRestActive);
}

#undef LOCTEXT_NAMESPACE
