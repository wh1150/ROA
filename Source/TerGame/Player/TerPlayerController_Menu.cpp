#include "Player/TerPlayerController.h"

#include "Character/TerCharacter.h"
#include "Engine/GameInstance.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Player/Combat/TerPlayerCombatStateComponent.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/Feature/TerMenuAccessTags.h"
#include "Player/TerPlayerState.h"
#include "UI/FrontEnd/TerPauseMenuWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"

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

	if (Source == ETerMenuOpenSource::PauseMenu && Screen == TerMenuAccessTags::Screen_SkillTree)
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("RestOnly", "휴식처에서만"));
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

	if (FeatureAccess->IsFeatureLocked(Feature))
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("FeatureLocked", "아직 잠겨 있습니다."));
	}

	if (Source != ETerMenuOpenSource::Event && IsPlayerInCombat(GetPawn()))
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("InCombat", "전투 중에는 열 수 없습니다."));
	}

	return true;
}

bool ATerPlayerController::TryOpenMenuScreen(
	FGameplayTag Screen, ETerMenuOpenSource Source, FText* OutBlockedReason)
{
	using namespace TerPlayerController_MenuPrivate;

	if (!CanOpenMenuScreen(Screen, Source, OutBlockedReason))
	{
		return false;
	}

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UGameInstance* GameInstance = GetGameInstance();
	UTerUIManagerSubsystem* Manager = GameInstance ? GameInstance->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!Manager || !Manager->IsPolicyInitializedForPlayer(LocalPlayer))
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("UINotReady", "UI가 준비되지 않았습니다."));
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

	FGameplayTag Feature;
	const FGameplayTag Extension = GetMenuScreenExtension(Screen, Feature);
	if (const UTerUIActivatableWidget* Existing = Manager->FindActiveExtensionWidgetForPlayer(
		LocalPlayer, Extension, true))
	{
		if (Existing->IsActivated())
		{
			return true;
		}

		return BlockMenuScreen(OutBlockedReason, LOCTEXT("ScreenCovered", "이미 다른 메뉴 뒤에 열려 있습니다."));
	}

	UTerUIActivatableWidget* Widget = Manager->PushExtensionWidgetForPlayer(
		LocalPlayer, UITags::UI_Layer_Menu, Extension);
	if (!Widget)
	{
		return BlockMenuScreen(OutBlockedReason, LOCTEXT("ScreenUnavailable", "메뉴를 열 수 없습니다."));
	}

	if (Source == ETerMenuOpenSource::Event)
	{
		CombatRestrictedMenuScreens.Remove(Extension);
	}
	else
	{
		// Push can run activation callbacks before the new widget is tracked.
		if (IsPlayerInCombat(GetPawn()))
		{
			Manager->ForgetExtensionWidget(Widget);
			Manager->RemoveWidgetForPlayer(LocalPlayer, UITags::UI_Layer_Menu, Widget);
			return BlockMenuScreen(OutBlockedReason, LOCTEXT("InCombat", "전투 중에는 열 수 없습니다."));
		}

		CombatRestrictedMenuScreens.Add(Extension, Widget);
	}

	return true;
}

void ATerPlayerController::HandleMenuCombatState(FGameplayTag Channel, const FTerCombatStateMessage& Message)
{
	if (!Message.bInCombat || !GetPawn() || Message.Instigator != GetPawn() || CombatRestrictedMenuScreens.IsEmpty())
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
		if (Widget && Widget == Manager->FindActiveExtensionWidgetForPlayer(LocalPlayer, Pair.Key, true))
		{
			Manager->ForgetExtensionWidget(Widget);
			Manager->RemoveWidgetForPlayer(LocalPlayer, UITags::UI_Layer_Menu, Widget);
		}
	}
}

#undef LOCTEXT_NAMESPACE
