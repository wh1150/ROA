#include "Player/TerPlayerController.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "AIController.h"
#include "Camera/TerPlayerCameraManager.h"
#include "Camera/Mode/TerCameraMode.h"
#include "Camera/TerCameraTags.h"
#include "UI/Companion/TerSugetPingWidget.h"
#include "UI/Companion/TerSugetCommandWheelWidget.h"
#include "UI/Companion/TerSugetLocationWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Physics/TerPhysics.h"
#include "GameFramework/PlayerInput.h"
#include "GameModes/TerGameMode.h"
#include "Suget/TerSuget.h"
#include "Suget/Customization/TerSugetCustomizationProvider.h"
#include "Suget/Scan/TerScanComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "InputActionValue.h"
#include "GameFramework/Pawn.h"
#include "Items/QuickBar/TerQuickBarComponent.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Player/Component/TerInteractionComponent.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Character/TerCharacter.h"
#include "Player/Input/TerInputConfig.h"
#include "Player/Input/TerUIInput.h"
#include "Player/Tutorial/TerTutorialComponent.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/Abilities/TerGameplayAbility_Rest.h"
#include "Player/Abilities/TerGameplayAbility_Portal.h"
#include "UI/FrontEnd/TerPauseMenuWidget.h"
#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerSaveSlotPopupWidget.h"
#include "UI/Popup/TerPopupPresenterComponent.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Save/TerSaveTags.h"
#include "LoadingScreenManager.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"
#include "UObject/ConstructorHelpers.h"
#include "World/Streaming/TerWorldStreamingSubsystem.h"

ATerPlayerController::ATerPlayerController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PlayerCameraManagerClass = ATerPlayerCameraManager::StaticClass();
	PopupPresenter = CreateDefaultSubobject<UTerPopupPresenterComponent>(TEXT("PopupPresenter"));
	SugetCommandLabels = {
		NSLOCTEXT("SugetCommandWheel", "Slot1", "1번"),
		NSLOCTEXT("SugetCommandWheel", "Slot2", "2번"),
		NSLOCTEXT("SugetCommandWheel", "Slot3", "3번"),
		NSLOCTEXT("SugetCommandWheel", "Slot4", "4번")
	};
}

void ATerPlayerController::SetCinematicMode(
	const bool bInCinematicMode,
	const bool bAffectsMovement,
	const bool bAffectsTurning)
{
	Super::SetCinematicMode(bInCinematicMode, bAffectsMovement, bAffectsTurning);
	if (ATerPlayerCameraManager* CameraManager = Cast<ATerPlayerCameraManager>(PlayerCameraManager))
	{
		CameraManager->SetCinematicEffectBlocked(this, bInCinematicMode);
	}
}

// ---------------- 락온 HUD 소유 및 대상 연결 ----------------

void ATerPlayerController::BeginPlay()
{
	Super::BeginPlay();
	InitializeCinematicInput();
	RefreshDeathPresentation();
	LastPlayerInputAt = GetWorld()->GetTimeSeconds();
	if (!IsLocalController())
	{
		return;
	}
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		MenuCombatStateListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_CombatState, this, &ThisClass::HandleMenuCombatState);
		RestPresentationListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_Rest_Presentation, this, &ThisClass::HandleRestPresentation);
	}
	BeginGameplayAudio();
	if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>())
	{
		LoadingVisibilityHandle = Loading->OnLoadingScreenVisibilityChangedDelegate().AddUObject(this, &ThisClass::HandleLoadingVisibilityChanged);
		HandleLoadingVisibilityChanged(Loading->GetLoadingScreenDisplayStatus());
	}
	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			if (UEnhancedInputUserSettings* UserSettings = Subsystem->GetUserSettings(); UserSettings && InputConfig)
			{
				for (const FTerInputMappingContextAndPriority& Mapping : InputConfig->DefaultMappings)
				{
					if (Mapping.InputMapping) { UserSettings->RegisterInputMappingContext(Mapping.InputMapping); }
				}
			}
		}
	}
}

void ATerPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EndGameplayAudio();
	MenuCombatStateListener.Unregister();
	RestPresentationListener.Unregister();
	CloseRestMenu();
	CombatRestrictedMenuScreens.Reset();
	ShutdownCinematicInput();
	if (ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>()) Loading->OnLoadingScreenVisibilityChangedDelegate().Remove(LoadingVisibilityHandle);
	bLoadingInputBlocked = false;
	StopDeathPresentation();
	if (ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr)
	{
		Mode->NotifyTransitionPawnChanging(this);
		Mode->CancelPlayerTransition(this);
	}
	CancelScreenFadeInternal();
	SetTransitionInputBlocked(false);
	ResetLeaveGame();
	RuntimeLoadListener.Unregister();
	FTSTicker::GetCoreTicker().RemoveTicker(LoadFailureTicker);
	LoadFailureTicker.Reset();
	bRuntimeLoadHoldsPause = false;
	if (LoadFailurePopup)
	{
		LoadFailurePopup->OnClosed.RemoveDynamic(this, &ThisClass::HandleLoadFailurePopupClosed);
		LoadFailurePopup->ClosePopup();
		LoadFailurePopup = nullptr;
	}
	if (ExternalLocationWidget) ExternalLocationWidget->SetMarkerData(FVector2D::ZeroVector, 0.0f, false);
	ExternalLocationWidget = nullptr;
	ClosePauseMenu();
	EndSugetPingAim();
	if (SugetPingWidget) SugetPingWidget->RemoveFromParent();
	SugetPingWidget = nullptr;
	if (SugetLocationWidget) SugetLocationWidget->RemoveFromParent();
	SugetLocationWidget = nullptr;
	CloseSugetCustomization();

	Super::EndPlay(EndPlayReason);
}

void ATerPlayerController::HandleLoadingVisibilityChanged(bool bVisible)
{
	bLoadingInputBlocked = bVisible;
	UpdateTransitionInputBlocker();
}

void ATerPlayerController::SetPawn(APawn* InPawn)
{
	if (InPawn != GetPawn())
	{
		if (ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr)
		{
			Mode->NotifyTransitionPawnChanging(this);
		}
		ResetLeaveGame();
		RemoveDeathCameraRequest();
		RemoveDeathScreen();
	}
	if (InPawn != GetPawn()) CloseSugetCustomization();
	EndSugetPingAim();
	ConsumedPingKeys.Reset();
	if (APawn* PreviousPawn = GetPawn(); PreviousPawn && PreviousPawn != InPawn)
	{
		AudioRestSession.Reset();
		CloseRestMenu();
		UTerGameplayAbility_Rest::AbortForCharacter(Cast<ATerCharacter>(PreviousPawn));
		UTerGameplayAbility_Portal::AbortForCharacter(Cast<ATerCharacter>(PreviousPawn));
		if (UTerLockOnComponent* LockOn = PreviousPawn->FindComponentByClass<UTerLockOnComponent>())
		{
			LockOn->InitializeLookInput(nullptr, nullptr, nullptr);
		}
	}
	Super::SetPawn(InPawn);
	UpdateGameplayAudio();
	if (UWorld* World = GetWorld())
	{
		if (auto* Time = World->GetSubsystem<UTerTimeControlSubsystem>()) Time->SetTimePlayer(InPawn);
	}
	InitializePawnLookInput();
	LastPlayerInputAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	HeldInputKeys.Reset();
	RefreshDeathPresentation();
}

bool ATerPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (IsTransitionInputBlocked())
	{
		HandleCinematicKey(Params.Key, Params.Event);
		return true;
	}
	// --- 뒤로·메뉴 키는 UTerInputConfig::UIMappings의 IMC로 판정한다(축 입력은 해당 없음).
	const bool bDigitalKey = !Params.Key.IsAnalog();
	const bool bBackKey = bDigitalKey && TerUIInput::IsActionKey(GetLocalPlayer(), TerPlayerTags::Input_UI_Back, Params.Key);
	const bool bMenuKey = bDigitalKey && TerUIInput::IsActionKey(GetLocalPlayer(), TerPlayerTags::Input_UI_Menu, Params.Key);
	// --- 나가기 대기 중에는 메뉴 키를 막는다. 저장 실패 안내가 뜬 뒤에는 뒤로 키가 안내까지 내려가게 둔다.
	if (IsLeaveGamePending() && (bBackKey ? GetLeaveGameState() != ETerLeaveGameState::SaveFailed : bMenuKey))
	{
		return true;
	}
	if (IsLocalController() && Params.Event == IE_Pressed && (bBackKey || bMenuKey)
		&& UTerGameplayAbility_Rest::ConsumeExitInput(Cast<ATerCharacter>(GetPawn())))
	{
		if (IsRestMenuOpen())
		{
			HandleRestMenuBack();
		}
		return true;
	}
	if (IsLocalController() && Params.Event == IE_Pressed && (bBackKey || bMenuKey) && !LoadFailurePopup)
	{
		const ATerPlayerState* State = GetPlayerState<ATerPlayerState>();
		const UTerTutorialComponent* Tutorial = State ? State->FindComponentByClass<UTerTutorialComponent>() : nullptr;
		if (Tutorial && !Tutorial->CanCloseScreen())
		{
			return true;
		}
	}
	// Use captured mouse deltas so selection stays centered without changing input mode.
	if (bSugetPingClickHeld && (Params.Key == EKeys::MouseX || Params.Key == EKeys::MouseY))
	{
		const float Scale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), 0.01f);
		if (Params.Key == EKeys::MouseX) SugetCommandWheelOffset.X += Params.AmountDepressed / Scale;
		else SugetCommandWheelOffset.Y -= Params.AmountDepressed / Scale;
		if (SugetCommandWheelOffset.SizeSquared() >= FMath::Square(12.0)) OpenSugetCommandWheel();
		SugetCommandWheelOffset = SugetCommandWheelOffset.GetClampedToMaxSize(180.0 * UTerSugetCommandWheelWidget::WheelScale);
		UpdateSugetCommandWheelWidget();
		return true;
	}
	if (bSugetPingClickHeld && Params.Key == EKeys::Mouse2D) return true;
	// Consume the complete click, including release after aim has already ended.
	if (ConsumedPingKeys.Contains(Params.Key))
	{
		if (Params.Event == IE_Released)
		{
			ConsumedPingKeys.Remove(Params.Key);
			if (Params.Key == EKeys::LeftMouseButton && bSugetPingClickHeld)
			{
				const bool bPlacePing = !bSugetCommandWheelOpen && IsAimingSugetPing();
				const bool bEndAim = bSugetCommandWheelOpen;
				if (bPlacePing) ConfirmSugetPing();
				if (bEndAim)
				{
					// Mark the interaction resolved before notifying HUD listeners.
					bSugetCommandWheelOpen = false;
					if (UTerSugetCommandWheelWidget* Wheel = GetSugetCommandWheelWidget()) Wheel->ConfirmSelection();
				}
				CloseSugetCommandWheel(false);
				if (bEndAim) EndSugetPingAim();
			}
		}
		return true;
	}
	if (IsLocalController() && Params.Event == IE_Pressed)
	{
		// --- UI 밖으로 포커스가 이동해도 같은 인벤토리 뒤로 가기 경로를 사용한다.
		if (bBackKey)
		{
			if (UTerInventoryScreen* InventoryScreen = ActiveInventoryScreen.Get())
			{
				InventoryScreen->RequestInventoryBack();
				return true;
			}
		}
		// The menu key opens the pause menu. Once open, back keys step back inside the menu widgets and a menu-only key (Start) closes everything.
		if (bMenuKey)
		{
			if (!IsPauseMenuOpen())
			{
				TogglePauseMenu();
				return true;
			}
			if (!bBackKey)
			{
				ClosePauseMenu();
				return true;
			}
		}
		if ((IsAimingSugetPing() || bSugetCommandWheelOpen) && (Params.Key == EKeys::LeftMouseButton || Params.Key == EKeys::RightMouseButton))
		{
			ConsumedPingKeys.Add(Params.Key);
			LastPlayerInputAt = GetWorld()->GetTimeSeconds();
			if (Params.Key == EKeys::LeftMouseButton)
			{
				bSugetPingClickHeld = true;
				bSugetCommandWheelOpen = false;
				SugetCommandWheelOffset = FVector2D::ZeroVector;
				bHasCommandWheelAimHit = GetSugetPingAimHit(CommandWheelAimHit);
			}
			else
			{
				const bool bCancelWheel = bSugetPingClickHeld;
				CloseSugetCommandWheel();
				if (bCancelWheel) EndSugetPingAim();
				else if (IsValid(ActiveSuget)) ActiveSuget->RecallToLeader();
			}
			return true;
		}
	}
	// Looking around must not end the companion's idle play. Include component axes of paired keys.
	const bool bCameraLook = Params.Key == EKeys::MouseX || Params.Key == EKeys::MouseY || Params.Key == EKeys::Mouse2D ||
		Params.Key == EKeys::Gamepad_RightX || Params.Key == EKeys::Gamepad_RightY || Params.Key == EKeys::Gamepad_Right2D;
	if (GetWorld() && !bCameraLook)
	{
		if (!Params.Key.IsAnalog())
		{
			if (Params.Event == IE_Pressed || Params.Event == IE_Repeat) HeldInputKeys.Add(Params.Key);
			else if (Params.Event == IE_Released) HeldInputKeys.Remove(Params.Key);
			LastPlayerInputAt = GetWorld()->GetTimeSeconds();
		}
		else if (FMath::Abs(Params.AmountDepressed) > 0.1f || !Params.AmountDepressed2D.IsNearlyZero(0.1f))
		{
			LastPlayerInputAt = GetWorld()->GetTimeSeconds();
		}
	}
	return Super::InputKey(Params);
}

void ATerPlayerController::FlushPressedKeys()
{
	ResetCinematicHold();
	// Focus loss cancels a pending click instead of placing a ping on return.
	const bool bCancelAim = bSugetCommandWheelOpen;
	CloseSugetCommandWheel();
	if (bCancelAim) EndSugetPingAim();
	ConsumedPingKeys.Reset();
	Super::FlushPressedKeys();
}

bool ATerPlayerController::TogglePauseMenu()
{
	if (const UAbilitySystemComponent* ASC = GetAbilitySystemComponent(); ASC && ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		return false;
	}
	if (IsTransitionInputBlocked())
	{
		return false;
	}
	if (IsLeaveGamePending())
	{
		return false;
	}
	if (!LoadFailurePopup)
	{
		const ATerPlayerState* State = GetPlayerState<ATerPlayerState>();
		const UTerTutorialComponent* Tutorial = State ? State->FindComponentByClass<UTerTutorialComponent>() : nullptr;
		if (Tutorial && !Tutorial->CanCloseScreen())
		{
			return false;
		}
	}
	if (const UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
		ASC && ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Portal))
	{
		return false;
	}
	// Rest consumes pause requests. The active rest menu handles Back itself.
	if (UTerGameplayAbility_Rest::ConsumeExitInput(Cast<ATerCharacter>(GetPawn())))
	{
		return false;
	}
	const UGameInstance* GameInstance = GetGameInstance();
	const UTerSaveGameSubsystem* Save = GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	const ULoadingScreenManager* Loading = GameInstance ? GameInstance->GetSubsystem<ULoadingScreenManager>() : nullptr;
	if (bRuntimeLoadHoldsPause || (Save && Save->IsRuntimeLoadPending()) || (Loading && Loading->GetLoadingScreenDisplayStatus()))
	{
		return false;
	}
	if (LoadFailurePopup)
	{
		LoadFailurePopup->ClosePopup();
		return true;
	}
	if (!IsLocalController())
	{
		return false;
	}
	if (IsPauseMenuOpen())
	{
		ClosePauseMenu();
		return true;
	}

	// An area transition polls streaming on world timers against real-time deadlines.
	// Pausing in the middle would stall it until those deadlines fail, so the menu cannot open until it ends.
	const UWorld* World = GetWorld();
	const UTerWorldStreamingSubsystem* Streaming = World ? World->GetSubsystem<UTerWorldStreamingSubsystem>() : nullptr;
	if (Streaming && Streaming->IsTransitionHeld())
	{
		return false;
	}

	UTerUIManagerSubsystem* Manager = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>()
		: nullptr;
	if (!Manager || !Manager->IsPolicyInitialized())
	{
		return false;
	}

	UTerPauseMenuWidget* Menu = Cast<UTerPauseMenuWidget>(Manager->PushExtensionWidgetForPlayer(
		GetLocalPlayer(), UITags::UI_Layer_Menu, UITags::UI_Extension_Menu_Pause));
	if (!Menu)
	{
		return false;
	}
	Menu->OnClosed.AddUniqueDynamic(this, &ThisClass::HandlePauseMenuClosed);
	UpdateSugetMarkerVisibility();
	SetPause(true);
	return true;
}

void ATerPlayerController::ClosePauseMenu()
{
	if (IsLeaveGamePending())
	{
		return;
	}
	if (LoadFailurePopup) LoadFailurePopup->ClosePopup();
	UTerUIManagerSubsystem* Manager = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (UTerPauseMenuWidget* Menu = Manager
		? Cast<UTerPauseMenuWidget>(Manager->FindActiveExtensionWidgetForPlayer(
			GetLocalPlayer(), UITags::UI_Extension_Menu_Pause, true)) : nullptr)
	{
		Menu->CloseMenu();
	}
}

bool ATerPlayerController::IsPauseMenuOpen() const
{
	const UTerUIManagerSubsystem* Manager = GetGameInstance()
		? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	return Manager && Manager->FindActiveExtensionWidgetForPlayer(
		GetLocalPlayer(), UITags::UI_Extension_Menu_Pause, true);
}

void ATerPlayerController::WatchRuntimeLoad(const int32 SlotIndex, TSubclassOf<UTerSaveSlotPopupWidget> PopupClass)
{
	FTSTicker::GetCoreTicker().RemoveTicker(LoadFailureTicker);
	LoadFailureTicker.Reset();
	RuntimeLoadListener.Unregister();
	bRuntimeLoadHoldsPause = true;
	bRuntimeLoadSucceeded = false;
	SetPause(true);
	WatchedLoadSlot = SlotIndex;
	LoadFailurePopupClass = PopupClass;
	RuntimeLoadListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
		TerSaveTags::Message_LoadCompleted, this, &ThisClass::HandleRuntimeLoadCompleted);
}

bool ATerPlayerController::AcquirePopupPause(FGuid RequestId)
{
	if (!RequestId.IsValid() || !IsLocalController() || !HasAuthority() || IsActorBeingDestroyed())
	{
		return false;
	}
	PopupPauseRequests.Add(RequestId);
	if (!IsPaused() && !SetPause(true))
	{
		PopupPauseRequests.Remove(RequestId);
		return false;
	}
	return PopupPauseRequests.Contains(RequestId);
}

void ATerPlayerController::ReleasePopupPause(FGuid RequestId)
{
	if (PopupPauseRequests.Remove(RequestId) > 0 && PopupPauseRequests.IsEmpty()
		&& !IsPauseMenuOpen() && !bRuntimeLoadHoldsPause && !LoadFailurePopup)
	{
		SetPause(false);
	}
}

void ATerPlayerController::HandleRuntimeLoadCompleted(FGameplayTag Channel, const FTerSaveOperationCompletedMessage& Message)
{
	// Rejections belong to a different request made while the accepted load is pending.
	if (Message.SlotIndex != WatchedLoadSlot || Message.Result == ETerSaveOperationResult::Rejected) return;
	RuntimeLoadListener.Unregister();
	FTSTicker::GetCoreTicker().RemoveTicker(LoadFailureTicker);
	LoadFailureTicker.Reset();
	if (Message.FailureReason == ETerSaveFailureReason::RuntimeNotReady)
	{
		ReleaseRuntimeLoadPause();
		return;
	}
	bRuntimeLoadSucceeded = Message.Result == ETerSaveOperationResult::Success;
	LoadFailureTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickLoadFailurePopup));
}

bool ATerPlayerController::TickLoadFailurePopup(float DeltaTime)
{
	const UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>();
	if (!Save || !Save->IsRuntimeReady() || !IsLocalController() || IsActorBeingDestroyed())
	{
		ReleaseRuntimeLoadPause();
		return false;
	}
	const ULoadingScreenManager* Loading = GetGameInstance()->GetSubsystem<ULoadingScreenManager>();
	if (Loading && Loading->GetLoadingScreenDisplayStatus()) return true;
	if (bRuntimeLoadSucceeded)
	{
		ReleaseRuntimeLoadPause();
		return false;
	}
	UTerUIManagerSubsystem* Manager = GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>();
	if (!Manager || !LoadFailurePopupClass)
	{
		ReleaseRuntimeLoadPause();
		return false;
	}
	LoadFailurePopup = Cast<UTerSaveSlotPopupWidget>(Manager->PushWidgetForPlayer(GetLocalPlayer(), UITags::UI_Layer_Modal, LoadFailurePopupClass));
	if (LoadFailurePopup)
	{
		LoadFailurePopup->OnClosed.AddUniqueDynamic(this, &ThisClass::HandleLoadFailurePopupClosed);
		LoadFailurePopup->ShowLoadFailure(WatchedLoadSlot);
		SetPause(true);
	}
	// A successfully opened failure popup now retains pause until it closes.
	ReleaseRuntimeLoadPause();
	return false;
}

void ATerPlayerController::ReleaseRuntimeLoadPause()
{
	const bool bHeldPause = bRuntimeLoadHoldsPause;
	bRuntimeLoadHoldsPause = false;
	if (bHeldPause && !IsPauseMenuOpen() && !LoadFailurePopup && PopupPauseRequests.IsEmpty())
	{
		SetPause(false);
	}
}

void ATerPlayerController::HandleLoadFailurePopupClosed()
{
	if (LoadFailurePopup) LoadFailurePopup->OnClosed.RemoveDynamic(this, &ThisClass::HandleLoadFailurePopupClosed);
	LoadFailurePopup = nullptr;
	if (!IsPauseMenuOpen() && !bRuntimeLoadHoldsPause && PopupPauseRequests.IsEmpty())
	{
		SetPause(false);
	}
}

void ATerPlayerController::HandlePauseMenuClosed()
{
	if (!bRuntimeLoadHoldsPause && !LoadFailurePopup && PopupPauseRequests.IsEmpty())
	{
		SetPause(false);
	}
	UpdateSugetMarkerVisibility();
}

void ATerPlayerController::UpdateSugetMarkerVisibility()
{
	// PauseMenu stays alive while its system menu and settings panels are open.
	const ESlateVisibility Visibility = IsPauseMenuOpen()
		? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible;
	if (SugetPingWidget) SugetPingWidget->SetVisibility(Visibility);
	UpdateSugetLocationWidget();
}

void ATerPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (IsLocalController())
	{
		if (GuardFacingPawn.IsValid()) UpdateGuardFacing();
		UTerPlayerAbilitySystemComponent* ASC = GetTerAbilitySystemComponent();
		AActor* Avatar = ASC ? ASC->GetAvatarActor() : nullptr;
		// Actor-info changes have no delegate. Check identity on the existing PC tick only.
		if (DeathPresentationASC.IsStale() || DeathPresentationASC.Get() != ASC
			|| DeathPresentationAvatar.IsStale() || DeathPresentationAvatar.Get() != Avatar
			|| (DeathCameraRequest.IsValid() && !DeathCamera.IsValid()))
		{
			RefreshDeathPresentation();
		}
		UpdateSugetLocationWidget();
	}
}

void ATerPlayerController::FaceGuardImpact(APawn* Defender, const FVector& FallbackDirection, AActor* FacingTarget)
{
	if (!HasAuthority() || !IsValid(Defender) || Defender != GetPawn()) return;
	const FVector FacingDirection = (IsValid(FacingTarget)
		? FacingTarget->GetActorLocation() - Defender->GetActorLocation()
		: FallbackDirection).GetSafeNormal2D();
	if (FacingDirection.IsNearlyZero()) return;
	const FRotator FacingRotation = FacingDirection.Rotation();

	if (!IsLocalController())
	{
		// Keep the server's defensive facing in sync with the owning client's turn.
		Defender->SetActorRotation(FacingRotation);
	}
	ClientFaceGuardImpact(Defender, FacingRotation.Yaw, FacingTarget);
}

void ATerPlayerController::ClientFaceGuardImpact_Implementation(APawn* Defender, const double TargetYaw, AActor* FacingTarget)
{
	if (!IsValid(Defender) || Defender != GetPawn() || IsTransitionInputBlocked()) return;
	GuardFacingPawn = Defender;
	GuardFacingTarget = FacingTarget;
	GuardFacingStartTime = GetWorld()->GetRealTimeSeconds();
	GuardFacingStartPawnYaw = Defender->GetActorRotation().Yaw;
	GuardFacingTargetYaw = TargetYaw;
}

void ATerPlayerController::UpdateGuardFacing()
{
	APawn* Defender = GuardFacingPawn.Get();
	if (!Defender || Defender != GetPawn() || IsTransitionInputBlocked())
	{
		GuardFacingPawn.Reset();
		return;
	}

	double TargetShift = 0.0;
	if (const AActor* FacingTarget = GuardFacingTarget.Get())
	{
		const FVector ToTarget = (FacingTarget->GetActorLocation() - Defender->GetActorLocation()).GetSafeNormal2D();
		if (!ToTarget.IsNearlyZero()) TargetShift = FMath::FindDeltaAngleDegrees(GuardFacingTargetYaw, ToTarget.Rotation().Yaw);
	}
	// Unwrap the moving target around the initial heading so near-180-degree turns keep the same side.
	const double Alpha = FMath::SmoothStep(0.0, 0.22, GetWorld()->GetRealTimeSeconds() - GuardFacingStartTime);
	FRotator PawnRotation = Defender->GetActorRotation();
	PawnRotation.Yaw = GuardFacingStartPawnYaw
		+ (FMath::FindDeltaAngleDegrees(GuardFacingStartPawnYaw, GuardFacingTargetYaw) + TargetShift) * Alpha;
	Defender->SetActorRotation(PawnRotation);
	if (Alpha >= 1.0) GuardFacingPawn.Reset();
}

UTerSugetLocationWidget* ATerPlayerController::GetSugetLocationWidget() const
{
	return ExternalLocationWidget ? ExternalLocationWidget.Get() : SugetLocationWidget.Get();
}

void ATerPlayerController::RegisterSugetLocationWidget(UTerSugetLocationWidget* Widget)
{
	if (!IsLocalController() || !IsValid(Widget) || Widget->GetOwningPlayer() != this || Widget == ExternalLocationWidget) return;
	if (UTerSugetLocationWidget* Previous = GetSugetLocationWidget()) Previous->SetMarkerData(FVector2D::ZeroVector, 0.0f, false);
	ExternalLocationWidget = Widget;
	UpdateSugetLocationWidget();
}

void ATerPlayerController::UnregisterSugetLocationWidget(UTerSugetLocationWidget* Widget)
{
	if (!Widget || Widget != ExternalLocationWidget) return;
	Widget->SetMarkerData(FVector2D::ZeroVector, 0.0f, false);
	ExternalLocationWidget = nullptr;
	UpdateSugetLocationWidget();
}

void ATerPlayerController::UpdateSugetLocationWidget()
{
	if (!IsLocalController()) return;
	if (!ExternalLocationWidget && !SugetLocationWidget && IsValid(ActiveSuget))
	{
		SugetLocationWidget = CreateWidget<UTerSugetLocationWidget>(this, UTerSugetLocationWidget::StaticClass());
		if (SugetLocationWidget) SugetLocationWidget->AddToPlayerScreen(21);
	}
	UTerSugetLocationWidget* Widget = GetSugetLocationWidget();
	if (!Widget) return;
	if (IsPauseMenuOpen() || !IsValid(ActiveSuget) || !GetPawn())
	{
		Widget->SetMarkerData(FVector2D::ZeroVector, 0.0f, false);
		return;
	}
	const float Distance = FVector::Distance(GetPawn()->GetActorLocation(), ActiveSuget->GetActorLocation());
	const FVector2D Size = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(this).GetLocalSize();
	if (Distance < SugetLocationMinDistance || Size.X <= 0.0 || Size.Y <= 0.0)
	{
		Widget->SetMarkerData(FVector2D::ZeroVector, Distance / 100.0f, false);
		return;
	}
	FVector CameraLocation;
	FRotator CameraRotation;
	GetPlayerViewPoint(CameraLocation, CameraRotation);
	const FVector Offset = ActiveSuget->GetActorLocation() - CameraLocation;
	const FRotationMatrix CameraBasis(CameraRotation);
	const bool bInFront = FVector::DotProduct(Offset, CameraBasis.GetUnitAxis(EAxis::X)) > 0.0;
	FVector2D ProjectedPosition = FVector2D::ZeroVector;
	const bool bProjected = bInFront && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(
		this, ActiveSuget->GetActorLocation(), ProjectedPosition, true);
	const bool bOnScreen = bProjected && ProjectedPosition.X >= 0.0 && ProjectedPosition.X <= Size.X &&
		ProjectedPosition.Y >= 0.0 && ProjectedPosition.Y <= Size.Y;
	const FVector2D Direction = bProjected ? ProjectedPosition - Size * 0.5 :
		FVector2D(FVector::DotProduct(Offset, CameraBasis.GetUnitAxis(EAxis::Y)),
			-FVector::DotProduct(Offset, CameraBasis.GetUnitAxis(EAxis::Z)));
	Widget->SetMarkerData(Direction, Distance / 100.0f, !bOnScreen);
}

void ATerPlayerController::RegisterInventoryScreen(UTerInventoryScreen* Screen)
{
	if (!IsValid(Screen) || Screen->GetOwningPlayer() != this) return;
	ActiveInventoryScreen = Screen;
	LastPlayerInputAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void ATerPlayerController::UnregisterInventoryScreen(UTerInventoryScreen* Screen)
{
	const bool bIsActiveScreen = ActiveInventoryScreen == Screen;
	if (PendingInventoryEntryScreen == Screen
		|| (bIsActiveScreen && PendingInventoryEntryScreen.IsExplicitlyNull()))
	{
		SetPendingInventoryEntrySlot(FGameplayTag());
	}
	if (!bIsActiveScreen)
	{
		return;
	}

	ActiveInventoryScreen.Reset();
	LastPlayerInputAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void ATerPlayerController::SetPendingInventoryEntrySlot(FGameplayTag Slot)
{
	PendingInventoryEntrySlot = Slot;
	PendingInventoryEntryScreen.Reset();
}

FGameplayTag ATerPlayerController::ConsumePendingInventoryEntrySlot(const UTerInventoryScreen* Screen)
{
	if (ActiveInventoryScreen.Get() != Screen
		|| (!PendingInventoryEntryScreen.IsExplicitlyNull() && PendingInventoryEntryScreen.Get() != Screen))
	{
		return FGameplayTag();
	}

	const FGameplayTag Slot = PendingInventoryEntrySlot;
	SetPendingInventoryEntrySlot(FGameplayTag());
	return Slot;
}

float ATerPlayerController::GetPlayerInactivitySeconds() const
{
	if (IsInventoryOpen() || bSugetPingClickHeld) return 0.0f;
	for (const FKey& Key : HeldInputKeys)
	{
		if (IsInputKeyDown(Key)) return 0.0f;
	}
	return GetWorld() ? FMath::Max(0.0, GetWorld()->GetTimeSeconds() - LastPlayerInputAt) : 0.0f;
}

bool ATerPlayerController::OpenSugetCustomization()
{
	if (!IsLocalController() || !IsValid(ActiveSuget)) return false;
	TArray<UActorComponent*> Components;
	GetComponents(Components);
	for (UActorComponent* Component : Components)
	{
		if (Component->GetClass()->ImplementsInterface(UTerSugetCustomizationProvider::StaticClass()) &&
			ITerSugetCustomizationProvider::Execute_OpenCustomization(Component, ActiveSuget))
		{
			EndSugetPingAim();
			HeldInputKeys.Reset();
			return true;
		}
	}
	return false;
}

void ATerPlayerController::CloseSugetCustomization()
{
	TArray<UActorComponent*> Components;
	GetComponents(Components);
	for (UActorComponent* Component : Components)
	{
		if (Component->GetClass()->ImplementsInterface(UTerSugetCustomizationProvider::StaticClass()))
			ITerSugetCustomizationProvider::Execute_CloseCustomization(Component);
	}
}

void ATerPlayerController::SugetCustomize()
{
	if (!OpenSugetCustomization())
		ClientMessage(TEXT("Suget customization could not open: feature inactive, no active Suget, or missing preview assets."));
}

UAbilitySystemComponent* ATerPlayerController::GetAbilitySystemComponent() const
{
	return GetTerAbilitySystemComponent();
}

UTerPlayerAbilitySystemComponent* ATerPlayerController::GetTerAbilitySystemComponent() const
{
	const ATerPlayerState* TerPlayerState = GetPlayerState<ATerPlayerState>();
	return TerPlayerState ? TerPlayerState->GetTerAbilitySystemComponent() : nullptr;
}

void ATerPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent);
	if (!EnhancedInputComponent || !InputConfig)
	{
		return;
	}

	// The PlayerController outlives possessed pawns, so ability actions are bound once.
	for (const FTerInputAction& Action : InputConfig->AbilityInputActions)
	{
		if (Action.InputAction && Action.InputTag.IsValid())
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Started, this, &ThisClass::Input_AbilityInputTagPressed, Action.InputTag);
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Completed, this, &ThisClass::Input_AbilityInputTagReleased, Action.InputTag);
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Canceled, this, &ThisClass::Input_AbilityInputTagReleased, Action.InputTag);
		}
	}

	for (const FTerInputAction& Action : InputConfig->NativeInputActions)
	{
		if (Action.InputAction && Action.InputTag == TerPlayerTags::Input_Respawn)
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Started, this, &ThisClass::Input_Respawn);
		}
		else if (Action.InputAction && (Action.InputTag == TerPlayerTags::Input_Look_Mouse
			|| Action.InputTag == TerPlayerTags::Input_Look_Gamepad))
		{
			EnhancedInputComponent->BindActionValue(Action.InputAction);
		}
		else if (Action.InputAction && Action.InputTag == TerPlayerTags::Input_LockOn)
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Started, this, &ThisClass::Input_LockOn);
		}
		else if (Action.InputAction && Action.InputTag == TerPlayerTags::Input_Scan)
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Started, this, &ThisClass::Input_Scan);
		}
		else if (Action.InputAction && Action.InputTag == TerPlayerTags::Input_CameraWheel)
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Triggered, this, &ThisClass::Input_CameraWheel);
		}
		else if (Action.InputAction && Action.InputTag == TerPlayerTags::Input_QuickBarSlot1)
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Started, this, &ThisClass::Input_QuickBarSlot, 0);
		}
		else if (Action.InputAction && Action.InputTag == TerPlayerTags::Input_QuickBarSlot2)
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Started, this, &ThisClass::Input_QuickBarSlot, 1);
		}
	}
	InitializePawnLookInput();
}

void ATerPlayerController::InitializePawnLookInput()
{
	APawn* ControlledPawn = GetPawn();
	UTerLockOnComponent* LockOn = ControlledPawn ? ControlledPawn->FindComponentByClass<UTerLockOnComponent>() : nullptr;
	if (!LockOn)
	{
		return;
	}

	const UInputAction* MouseAction = nullptr;
	const UInputAction* GamepadAction = nullptr;
	if (InputConfig)
	{
		for (const FTerInputAction& Action : InputConfig->NativeInputActions)
		{
			if (Action.InputTag == TerPlayerTags::Input_Look_Mouse)
			{
				MouseAction = Action.InputAction;
			}
			else if (Action.InputTag == TerPlayerTags::Input_Look_Gamepad)
			{
				GamepadAction = Action.InputAction;
			}
		}
	}
	LockOn->InitializeLookInput(Cast<UEnhancedInputComponent>(InputComponent), MouseAction, GamepadAction);
}

void ATerPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	RefreshDeathPresentation();

	AddInputMappings();

	// Experience loading can spawn the player after placed companions have begun play.
	if (InPawn && GetWorld()->GetNetMode() == NM_Standalone)
	{
		for (TActorIterator<ATerSuget> It(GetWorld()); It; ++It)
		{
			ATerSuget* Suget = *It;
			AActor* SugetOwner = Suget->GetOwner();
			const bool bOwnedBySugetAI = Cast<AAIController>(SugetOwner) && SugetOwner == Suget->GetController();
			if (!IsValid(Suget->GetCompanionLeader()) &&
				(!SugetOwner || SugetOwner == this || SugetOwner == InPawn || bOwnedBySugetAI))
			{
				Suget->SetCompanionLeader(InPawn);
			}
		}
	}
}

void ATerPlayerController::OnUnPossess()
{
	RemoveInputMappings();

	Super::OnUnPossess();
}

void ATerPlayerController::AddInputMappings()
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Subsystem || !InputConfig)
	{
		return;
	}

	for (const FTerInputMappingContextAndPriority& Mapping : InputConfig->DefaultMappings)
	{
		if (Mapping.InputMapping)
		{
			FModifyContextOptions Options;
			Options.bNotifyUserSettings = true;
			Subsystem->AddMappingContext(Mapping.InputMapping, Mapping.Priority, Options);
		}
	}
}

void ATerPlayerController::RemoveInputMappings()
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Subsystem)
	{
		return;
	}
	if (!InputConfig) { return; }

	for (const FTerInputMappingContextAndPriority& Mapping : InputConfig->DefaultMappings)
	{
		if (Mapping.InputMapping)
		{
			Subsystem->RemoveMappingContext(Mapping.InputMapping);
		}
	}
}

void ATerPlayerController::Input_AbilityInputTagPressed(FGameplayTag InputTag)
{
	if (IsTransitionInputBlocked())
	{
		return;
	}
	if (UTerPlayerAbilitySystemComponent* AbilitySystemComponent = GetTerAbilitySystemComponent())
	{
		AbilitySystemComponent->AbilityInputTagPressed(InputTag);
	}
}

void ATerPlayerController::Input_AbilityInputTagReleased(FGameplayTag InputTag)
{
	if (UTerPlayerAbilitySystemComponent* AbilitySystemComponent = GetTerAbilitySystemComponent())
	{
		AbilitySystemComponent->AbilityInputTagReleased(InputTag);
	}
}

void ATerPlayerController::Input_LockOn()
{
	if (IsTransitionInputBlocked())
	{
		return;
	}
	if (const UTerPlayerAbilitySystemComponent* ASC = GetTerAbilitySystemComponent();
		ASC && (ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest)
			|| ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Portal)))
	{
		return;
	}
	if (IsAimingSugetPing()) return;
	const APawn* ControlledPawn = GetPawn();
	if (UTerLockOnComponent* LockOnComponent = ControlledPawn ? ControlledPawn->FindComponentByClass<UTerLockOnComponent>() : nullptr)
	{
		LockOnComponent->ToggleLockOn();
	}
}

void ATerPlayerController::Input_Scan()
{
	if (IsTransitionInputBlocked())
	{
		return;
	}
	if (const UTerPlayerAbilitySystemComponent* ASC = GetTerAbilitySystemComponent();
		ASC && (ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest)
			|| ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Portal)))
	{
		return;
	}
	if (!IsLocalController() || !IsValid(ActiveSuget) || !ActiveSuget->CanScan())
	{
		return;
	}

	if (UTerScanComponent* ScanComponent = ActiveSuget->GetScanComponent())
	{
		ScanComponent->PulseScan(this);
	}
}

void ATerPlayerController::Input_InteractionWheel(const FInputActionValue& Value)
{
	if (IsTransitionInputBlocked())
	{
		return;
	}
	if (const UTerPlayerAbilitySystemComponent* ASC = GetTerAbilitySystemComponent();
		ASC && (ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest)
			|| ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Portal)))
	{
		return;
	}
	ATerCharacter* TerCharacter = Cast<ATerCharacter>(GetPawn());
	const float WheelDelta = Value.Get<float>();
	if (FMath::IsNearlyZero(WheelDelta))
	{
		return;
	}

	// Preserved interaction behavior; this handler is intentionally not bound to input.
	UTerInteractionComponent* Interaction = TerCharacter ? TerCharacter->GetInteractionComponent() : nullptr;
	if (Interaction && Interaction->HasOptions())
	{
		Interaction->CycleSelection(WheelDelta > 0.0f ? -1 : 1);
	}
	else if (UTerCameraComponent* CameraComponent = UTerCameraComponent::FindCameraComponent(GetPawn()))
	{
		CameraComponent->StepZoom(WheelDelta > 0.0f ? -1 : 1);
	}
}

void ATerPlayerController::Input_CameraWheel(const FInputActionValue& Value)
{
	if (IsTransitionInputBlocked())
	{
		return;
	}
	if (const UTerPlayerAbilitySystemComponent* ASC = GetTerAbilitySystemComponent();
		ASC && (ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest)
			|| ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Portal)))
	{
		return;
	}
	const float WheelDelta = Value.Get<float>();
	if (FMath::IsNearlyZero(WheelDelta))
	{
		return;
	}

	if (TrySwitchLockOnTargetFromWheel(WheelDelta))
	{
		return;
	}
	if (UTerCameraComponent* CameraComponent = UTerCameraComponent::FindCameraComponent(GetPawn()))
	{
		CameraComponent->StepZoom(WheelDelta > 0.0f ? -1 : 1);
	}
}

bool ATerPlayerController::TrySwitchLockOnTargetFromWheel(float WheelDelta)
{
	ATerCharacter* TerCharacter = Cast<ATerCharacter>(GetPawn());
	const UTerGameUserSettings* Settings = Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings());
	UTerLockOnComponent* LockOn = TerCharacter ? TerCharacter->GetLockOnComponent() : nullptr;
	if (LockOn && LockOn->IsLockedOn()
		&& (!Settings || Settings->GetLockOnMouseSwitchMode() == ETerLockOnMouseSwitchMode::Wheel))
	{
		LockOn->RequestCycleLockOnTarget(WheelDelta > 0.0f ? -1 : 1);
		return true;
	}
	return false;
}

void ATerPlayerController::Input_QuickBarSlot(const int32 SlotIndex)
{
	if (IsTransitionInputBlocked())
	{
		return;
	}
	if (const UTerPlayerAbilitySystemComponent* ASC = GetTerAbilitySystemComponent();
		ASC && (ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest)
			|| ASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Portal)))
	{
		return;
	}
	ATerPlayerState* TerPlayerState = GetPlayerState<ATerPlayerState>();
	if (UTerQuickBarComponent* QuickBar = TerPlayerState ? TerPlayerState->GetQuickBarComponent() : nullptr)
	{
		QuickBar->UseSlot(SlotIndex, this);
	}
}

void ATerPlayerController::RegisterActiveSuget(ATerSuget* Suget)
{
	if (IsValid(Suget))
	{
		ActiveSuget = Suget;
		UpdateSugetLocationWidget();
	}
}

void ATerPlayerController::UnregisterActiveSuget(ATerSuget* Suget)
{
	if (ActiveSuget == Suget)
	{
		if (SugetLocationWidget) SugetLocationWidget->RemoveFromParent();
		SugetLocationWidget = nullptr;
		CloseSugetCustomization();
		EndSugetPingAim();
		ActiveSuget = nullptr;
		UpdateSugetLocationWidget();
	}
}

void ATerPlayerController::BeginSugetPingAim()
{
	if (IsAimingSugetPing())
	{
		return;
	}

	const ATerCharacter* PlayerCharacter = Cast<ATerCharacter>(GetPawn());
	if (!PlayerCharacter)
	{
		return;
	}

	const TSubclassOf<UTerCameraMode> PingCameraModeClass = PlayerCharacter->GetPingCameraModeClass();
	if (!PingCameraModeClass)
	{
		return;
	}

	UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(GetPawn());
	if (!Camera) return;
	if (!SugetPingWidget)
	{
		if (!SugetPingWidgetClass) return;
		SugetPingWidget = CreateWidget<UTerSugetPingWidget>(this, SugetPingWidgetClass);
		if (!SugetPingWidget) return;
		SugetPingWidget->AddToPlayerScreen(30);
		UpdateSugetMarkerVisibility();
	}
	UpdateSugetCommandWheelWidget();
	// Release only held mouse actions; movement and other held keys must survive aim toggling.
	if (PlayerInput)
	{
		for (const FKey& Key : {EKeys::LeftMouseButton, EKeys::RightMouseButton})
		{
			if (!IsInputKeyDown(Key)) continue;
			FInputKeyEventArgs ReleaseEvent;
			ReleaseEvent.Key = Key;
			ReleaseEvent.Event = IE_Released;
			ReleaseEvent.AmountDepressed = 0.0f;
			PlayerInput->InputKey(ReleaseEvent);
			ConsumedPingKeys.Add(Key);
			HeldInputKeys.Remove(Key);
		}
	}
	PingCamera = Camera;
	PingCameraRequest = Camera->PushCameraRequest(PingCameraModeClass, TerCameraTags::Request_CompanionAim);
	LastPlayerInputAt = GetWorld()->GetTimeSeconds();
}

void ATerPlayerController::EndSugetPingAim()
{
	CloseSugetCommandWheel();
	if (UTerCameraComponent* Camera = PingCamera.Get()) Camera->RemoveCameraRequest(PingCameraRequest);
	PingCameraRequest.Reset();
	PingCamera.Reset();
}

void ATerPlayerController::SetSugetWheelPresentation(ETerSugetWheelPresentation Presentation)
{
	if (Presentation == SugetWheelPresentation) return;
	CloseSugetCommandWheel();
	SugetWheelPresentation = Presentation;
}

void ATerPlayerController::SugetWheelMode(int32 Mode)
{
	if (Mode < 1 || Mode > 3)
	{
		ClientMessage(TEXT("SugetWheelMode 1: Center + Blur | 2: Center + Clear Aim | 3: Right Wheel + Clear View"));
		return;
	}
	SetSugetWheelPresentation(static_cast<ETerSugetWheelPresentation>(Mode - 1));
	ClientMessage(FString::Printf(TEXT("Suget wheel mode: %d"), Mode));
}

void ATerPlayerController::OpenSugetCommandWheel()
{
	if (bSugetCommandWheelOpen) return;
	bSugetCommandWheelOpen = true;
	ABossBaseCharacter* Boss = bHasCommandWheelAimHit ? Cast<ABossBaseCharacter>(CommandWheelAimHit.GetActor()) : nullptr;
	UTerLockOnComponent* LockOn = GetPawn() ? GetPawn()->FindComponentByClass<UTerLockOnComponent>() : nullptr;
	if (IsValid(Boss) && LockOn && LockOn->StartLockOnTarget(Boss))
	{
		SugetWheelLockOnComponent = LockOn;
		// Keep ping aim on top for its zoom; combat lock-on persists after the wheel closes.
	}
	UpdateSugetCommandWheelWidget();
}

void ATerPlayerController::CloseSugetCommandWheel(bool bNotifyCancellation)
{
	const bool bWasOpen = bSugetCommandWheelOpen;
	bSugetCommandWheelOpen = false;
	SugetWheelLockOnComponent.Reset();
	if (bWasOpen && bNotifyCancellation)
	{
		if (UTerSugetCommandWheelWidget* Wheel = GetSugetCommandWheelWidget()) Wheel->CancelSelection();
	}
	bHasCommandWheelAimHit = false;
	bSugetPingClickHeld = false;
	bSugetCommandWheelOpen = false;
	SugetCommandWheelOffset = FVector2D::ZeroVector;
	UpdateSugetCommandWheelWidget();
}

UTerSugetCommandWheelWidget* ATerPlayerController::GetSugetCommandWheelWidget() const
{
	return ExternalCommandWheelWidget ? ExternalCommandWheelWidget.Get() :
		(SugetPingWidget ? SugetPingWidget->GetCommandWheelWidget() : nullptr);
}

void ATerPlayerController::RegisterSugetCommandWheelWidget(UTerSugetCommandWheelWidget* Widget)
{
	if (!IsValid(Widget) || Widget->GetOwningPlayer() != this || Widget == ExternalCommandWheelWidget) return;
	if (UTerSugetCommandWheelWidget* Previous = GetSugetCommandWheelWidget()) Previous->SetWheelOpen(false);
	ExternalCommandWheelWidget = Widget;
	UpdateSugetCommandWheelWidget();
}

void ATerPlayerController::UnregisterSugetCommandWheelWidget(UTerSugetCommandWheelWidget* Widget)
{
	if (!Widget || Widget != ExternalCommandWheelWidget) return;
	Widget->SetWheelOpen(false);
	ExternalCommandWheelWidget = nullptr;
	UpdateSugetCommandWheelWidget();
}

void ATerPlayerController::UpdateSugetCommandWheelWidget()
{
	if (ExternalCommandWheelWidget && SugetPingWidget)
	{
		SugetPingWidget->GetCommandWheelWidget()->SetWheelOpen(false);
	}
	if (UTerSugetCommandWheelWidget* Wheel = GetSugetCommandWheelWidget())
	{
		Wheel->SetLabels(SugetCommandLabels);
		Wheel->SetWheelOpen(bSugetCommandWheelOpen);
		Wheel->SetDragOffset(SugetCommandWheelOffset);
	}
}

bool ATerPlayerController::GetSugetPingAimHit(FHitResult& Hit) const
{
	if (!GetWorld() || !GetPawn() || !IsValid(ActiveSuget)) return false;
	if (bSugetPingClickHeld && bHasCommandWheelAimHit)
	{
		Hit = CommandWheelAimHit;
		if (bSugetCommandWheelOpen && SugetWheelLockOnComponent.IsValid())
		{
			FVector TargetLocation;
			if (!GetSugetHeldAimLocation(TargetLocation)) return false;
			Hit.ImpactPoint = TargetLocation;
			Hit.Location = TargetLocation;
		}
		return true;
	}
	FVector Origin;
	FRotator Rotation;
	GetPlayerViewPoint(Origin, Rotation);
	const FVector Direction = Rotation.Vector();
	const FVector Offset = Origin - GetPawn()->GetActorLocation();
	const double Projection = FVector::DotProduct(Offset, Direction);
	const auto BoundaryDistance = [&](float Radius)
	{
		const double Discriminant = Projection * Projection + FMath::Square(Radius) - Offset.SizeSquared();
		return Discriminant >= 0.0 ? -Projection + FMath::Sqrt(Discriminant) : -1.0;
	};
	const double AirDistance = BoundaryDistance(ATerSuget::PingMaximumRange);
	const double StructureDistance = BoundaryDistance(ATerSuget::PingStructureMaximumRange);
	if (AirDistance <= 0.0 || StructureDistance <= 0.0) return false;
	const FVector TraceEnd = Origin + Direction * StructureDistance;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SugetPingAim), false, GetPawn());
	Params.AddIgnoredActor(ActiveSuget);
	const bool bSurfaceHit = GetWorld()->LineTraceSingleByChannel(Hit, Origin, TraceEnd, ECC_Visibility, Params);
	// Boss capsules intentionally ignore Visibility. Query Enemy objects, clipped by the visible surface.
	FCollisionObjectQueryParams EnemyObjects;
	EnemyObjects.AddObjectTypesToQuery(TerObjectType::Enemy);
	TArray<FHitResult> EnemyHits;
	GetWorld()->LineTraceMultiByObjectType(EnemyHits, Origin, bSurfaceHit ? Hit.ImpactPoint : TraceEnd, EnemyObjects, Params);
	for (const FHitResult& EnemyHit : EnemyHits)
	{
		const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(EnemyHit.GetActor());
		FVector TargetLocation;
		if (IsValid(Boss) && Boss->TryGetLockOnLocation(TargetLocation))
		{
			Hit = EnemyHit;
			return true;
		}
	}
	if (!bSurfaceHit)
	{
		// No surface within 50m: place an air ping on the original 30m sphere.
		Hit = FHitResult();
		Hit.Location = Origin + Direction * AirDistance;
		Hit.ImpactPoint = Hit.Location;
	}
	return true;
}

bool ATerPlayerController::IsSugetWheelLockOnActive() const
{
	const UTerLockOnComponent* LockOn = SugetWheelLockOnComponent.Get();
	return bSugetCommandWheelOpen && LockOn && LockOn->IsLockedOn();
}

bool ATerPlayerController::GetSugetHeldAimLocation(FVector& OutLocation) const
{
	if (!IsAimingSugetPing() || !bSugetPingClickHeld || !bHasCommandWheelAimHit) return false;
	if (bSugetCommandWheelOpen && SugetWheelLockOnComponent.IsValid())
	{
		return SugetWheelLockOnComponent->GetLockOnTargetLocation(OutLocation);
	}
	OutLocation = CommandWheelAimHit.ImpactPoint;
	return true;
}

void ATerPlayerController::ConfirmSugetPing()
{
	FHitResult Hit;
	if (!GetSugetPingAimHit(Hit)) return;
	FVector PingLocation = Hit.ImpactPoint;
	FVector PingNormal = Hit.ImpactNormal;
	UStaticMeshComponent* Structure = Cast<UStaticMeshComponent>(Hit.GetComponent());
	if (Structure && Structure->GetCollisionObjectType() == ECC_WorldStatic && Hit.GetActor())
	{
		FVector Center;
		FVector HalfExtent;
		Hit.GetActor()->GetActorBounds(true, Center, HalfExtent);
		// Bounds are in world space, so rotation and placed-instance scale are included.
		constexpr float MaximumStructureHeight = 300.0f;
		if (HalfExtent.Z > 0.0f && HalfExtent.Z * 2.0f <= MaximumStructureHeight)
		{
			// Keep the ping's horizontal position near the selected edge instead of moving to the center.
			// A small inward offset avoids tracing exactly along a side-face boundary.
			const FVector TopProbe = Hit.ImpactPoint - Hit.ImpactNormal.GetSafeNormal2D() * 1.0f;
			const FVector TraceStart(TopProbe.X, TopProbe.Y, Center.Z + HalfExtent.Z + 10.0f);
			const FVector TraceEnd(TopProbe.X, TopProbe.Y, Center.Z - HalfExtent.Z - 10.0f);
			FHitResult TopHit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(SugetPingStructureTop), true);
			if (Structure->LineTraceComponent(TopHit, TraceStart, TraceEnd, Params) && TopHit.ImpactNormal.Z > KINDA_SMALL_NUMBER)
			{
				PingLocation = TopHit.ImpactPoint;
				PingNormal = FVector::UpVector;
			}
		}
	}
	if (ActiveSuget->MoveToPing(PingLocation, PingNormal, Hit.bBlockingHit))
	{
		EndSugetPingAim();
	}
}
