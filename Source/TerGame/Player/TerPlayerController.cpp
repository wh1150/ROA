#include "Player/TerPlayerController.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Camera/TerPlayerCameraManager.h"
#include "Camera/TerCameraMode_SugetAim.h"
#include "UI/Companion/TerSugetPingWidget.h"
#include "GameFramework/PlayerInput.h"
#include "Companion/TerSuget.h"
#include "Companion/Customization/TerSugetCustomizationProvider.h"
#include "Companion/Scan/TerScanComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "InputKeyEventArgs.h"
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
	PingCameraModeClass = UTerCameraMode_SugetAim::StaticClass();
}

// ---------------- 락온 HUD 소유 및 대상 연결 ----------------

void ATerPlayerController::BeginPlay()
{
	Super::BeginPlay();
	LastPlayerInputAt = GetWorld()->GetTimeSeconds();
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
	EndSugetPingAim();
	if (SugetPingWidget) SugetPingWidget->RemoveFromParent();
	SugetPingWidget = nullptr;
	CloseSugetCustomization();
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
	if (InPawn != GetPawn()) CloseSugetCustomization();
	EndSugetPingAim();
	ConsumedPingKeys.Reset();
	Super::SetPawn(InPawn);
	LastPlayerInputAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	HeldInputKeys.Reset();
	BindLockOnHUD(InPawn);
}

bool ATerPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// Consume the complete click, including release after aim has already ended.
	if (ConsumedPingKeys.Contains(Params.Key))
	{
		if (Params.Event == IE_Released) ConsumedPingKeys.Remove(Params.Key);
		return true;
	}
	if (IsLocalController() && Params.Event == IE_Pressed)
	{
		if (Params.Key == EKeys::T && !bShowMouseCursor && IsValid(ActiveSuget) && GetPawn())
		{
			if (IsAimingSugetPing()) EndSugetPingAim();
			else BeginSugetPingAim();
			ConsumedPingKeys.Add(Params.Key);
			LastPlayerInputAt = GetWorld()->GetTimeSeconds();
			return true;
		}
		if (IsAimingSugetPing() && (Params.Key == EKeys::LeftMouseButton || Params.Key == EKeys::RightMouseButton))
		{
			ConsumedPingKeys.Add(Params.Key);
			LastPlayerInputAt = GetWorld()->GetTimeSeconds();
			if (Params.Key == EKeys::LeftMouseButton) ConfirmSugetPing();
			else if (IsValid(ActiveSuget)) ActiveSuget->RecallToLeader();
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

float ATerPlayerController::GetPlayerInactivitySeconds() const
{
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
	if (IsAimingSugetPing()) return;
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
		CloseSugetCustomization();
		EndSugetPingAim();
		ActiveSuget = nullptr;
	}
}

void ATerPlayerController::BeginSugetPingAim()
{
	if (IsAimingSugetPing() || !PingCameraModeClass) return;
	UTerCameraComponent* Camera = UTerCameraComponent::FindCameraComponent(GetPawn());
	if (!Camera) return;
	if (!SugetPingWidget)
	{
		SugetPingWidget = CreateWidget<UTerSugetPingWidget>(this);
		if (!SugetPingWidget) return;
		SugetPingWidget->AddToPlayerScreen(30);
	}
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
	if (UTerLockOnComponent* LockOn = GetPawn()->FindComponentByClass<UTerLockOnComponent>())
	{
		if (LockOn->GetLockOnTarget()) LockOn->ToggleLockOn();
	}
	PingCamera = Camera;
	PingCameraRequest = Camera->PushCameraRequest(PingCameraModeClass, FGameplayTag(), 100);
	LastPlayerInputAt = GetWorld()->GetTimeSeconds();
}

void ATerPlayerController::EndSugetPingAim()
{
	if (UTerCameraComponent* Camera = PingCamera.Get()) Camera->RemoveCameraRequest(PingCameraRequest);
	PingCameraRequest.Reset();
	PingCamera.Reset();
}

bool ATerPlayerController::GetSugetPingAimHit(FHitResult& Hit) const
{
	if (!GetWorld() || !GetPawn() || !IsValid(ActiveSuget)) return false;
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
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Origin, TraceEnd, ECC_Visibility, Params))
	{
		// No surface within 50m: place an air ping on the original 30m sphere.
		Hit = FHitResult();
		Hit.Location = Origin + Direction * AirDistance;
		Hit.ImpactPoint = Hit.Location;
	}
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
