#include "Player/TerPlayerController.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Camera/TerPlayerCameraManager.h"
#include "Companion/TerSuget.h"
#include "Companion/Scan/TerScanComponent.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "GameFramework/Pawn.h"
#include "Items/QuickBar/TerQuickBarComponent.h"
#include "Player/Component/TerLockOnComponent.h"
#include "Player/Component/TerInteractionComponent.h"
#include "Character/TerCharacter.h"
#include "Player/Input/TerInputConfig.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "UI/TargetInfo/TerTargetInfoComponent.h"
#include "UI/TargetInfo/TerTargetInfoWidget.h"
#include "UI/Foundation/TerHUDSurfaceWidget.h"

ATerPlayerController::ATerPlayerController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PlayerCameraManagerClass = ATerPlayerCameraManager::StaticClass();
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
	if (!IsLocalController())
	{
		return;
	}
	if (LockOnHUDClass)
	{
		LockOnHUDRoot = CreateWidget<UUserWidget>(this, LockOnHUDClass);
		LockOnHUD = Cast<UTerTargetInfoWidget>(
			UTerHUDSurfaceWidget::FindHUDContent(LockOnHUDRoot));
		if (LockOnHUD)
		{
			// 표시 입력은 락온 컴포넌트의 상태로 제어한다. WBP 기본값은 유지한다.
			LockOnHUD->ToggleInputAction = nullptr;
			LockOnHUD->OnLockOnEntryFinished.AddUniqueDynamic(
				this, &ThisClass::HandleLockOnEntryFinished);
			LockOnHUD->SetTargetInfoEnabled(false);
			if (LockOnHUDRoot != LockOnHUD) LockOnHUD->SetHUDRoot(LockOnHUDRoot);
			LockOnHUD->AddHUDToPlayerScreen();
		}
	}
	BindLockOnHUD(GetPawn());
}

void ATerPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	BindLockOnHUD(nullptr);
	if (LockOnHUD)
	{
		LockOnHUD->RemoveFromParent();
		LockOnHUD = nullptr;
	}
	LockOnHUDRoot = nullptr;
	Super::EndPlay(EndPlayReason);
}

void ATerPlayerController::SetPawn(APawn* InPawn)
{
	Super::SetPawn(InPawn);
	BindLockOnHUD(InPawn);
}

void ATerPlayerController::BindLockOnHUD(APawn* InPawn)
{
	if (UTerLockOnComponent* PreviousLockOn = HUDLockOnComponent.Get())
	{
		PreviousLockOn->OnLockOnTargetChanged.RemoveDynamic(
			this, &ThisClass::HandleLockOnTargetChanged);
	}
	UTerLockOnComponent* LockOn = IsLocalController() && InPawn
		? InPawn->FindComponentByClass<UTerLockOnComponent>() : nullptr;
	HUDLockOnComponent = LockOn;
	if (LockOn)
	{
		LockOn->OnLockOnTargetChanged.AddUniqueDynamic(
			this, &ThisClass::HandleLockOnTargetChanged);
	}
	HandleLockOnTargetChanged(LockOn ? LockOn->GetLockOnTarget() : nullptr);
}

void ATerPlayerController::HandleLockOnTargetChanged(AActor* NewTarget)
{
	if (!LockOnHUD)
	{
		return;
	}
	UTerTargetInfoComponent* Info = IsValid(NewTarget)
		? NewTarget->FindComponentByClass<UTerTargetInfoComponent>() : nullptr;
	if (!Info)
	{
		LockOnHUD->HideLockOnTarget();
		return;
	}
	LockOnHUD->SetLockOnTarget(Info);
	LockOnHUD->SetTargetInfoEnabled(Info != nullptr);
	// on/off와 타겟 교체 모두 오너의 완료 기록으로 전체 입장 연출 여부를 결정한다.
	const UTerLockOnComponent* LockOn = HUDLockOnComponent.Get();
	if (LockOn && LockOn->HasCompletedLockOnEntry(NewTarget))
	{
		LockOnHUD->PlayTargetChangeAnimation();
	}
	else
	{
		LockOnHUD->PlayLockOnAnimation();
	}
}

void ATerPlayerController::HandleLockOnEntryFinished(AActor* Target)
{
	if (UTerLockOnComponent* LockOn = HUDLockOnComponent.Get())
	{
		LockOn->CompleteLockOnEntry(Target);
	}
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
		if (Action.InputAction && Action.InputTag == TerPlayerTags::Input_LockOn)
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Started, this, &ThisClass::Input_LockOn);
		}
		else if (Action.InputAction && Action.InputTag == TerPlayerTags::Input_Scan)
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Started, this, &ThisClass::Input_Scan);
		}
		else if (Action.InputAction && Action.InputTag == TerPlayerTags::Input_InteractionWheel)
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Triggered, this, &ThisClass::Input_InteractionWheel);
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
}

void ATerPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	AddInputMappings();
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
			Subsystem->AddMappingContext(Mapping.InputMapping, Mapping.Priority);
		}
	}
}

void ATerPlayerController::RemoveInputMappings()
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
			Subsystem->RemoveMappingContext(Mapping.InputMapping);
		}
	}
}

void ATerPlayerController::Input_AbilityInputTagPressed(FGameplayTag InputTag)
{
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
	const APawn* ControlledPawn = GetPawn();
	if (UTerLockOnComponent* LockOnComponent = ControlledPawn ? ControlledPawn->FindComponentByClass<UTerLockOnComponent>() : nullptr)
	{
		LockOnComponent->ToggleLockOn();
	}
}

void ATerPlayerController::Input_Scan()
{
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
	ATerCharacter* TerCharacter = Cast<ATerCharacter>(GetPawn());
	const float WheelDelta = Value.Get<float>();
	if (UTerInteractionComponent* Interaction = TerCharacter ? TerCharacter->GetInteractionComponent() : nullptr; Interaction && Interaction->HasOptions() && !FMath::IsNearlyZero(WheelDelta))
	{
		Interaction->CycleSelection(WheelDelta > 0.0f ? -1 : 1);
	}
}

void ATerPlayerController::Input_QuickBarSlot(const int32 SlotIndex)
{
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
	}
}

void ATerPlayerController::UnregisterActiveSuget(ATerSuget* Suget)
{
	if (ActiveSuget == Suget)
	{
		ActiveSuget = nullptr;
	}
}
