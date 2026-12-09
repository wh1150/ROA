#include "Player/Component/TerLockOnComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "CollisionQueryParams.h"
#include "Combat/TerCombatGameplayTags.h"

#include "Camera/Mode/TerCameraMode_LockOn.h"
#include "Camera/TerCameraTags.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Boss/TerBossArmorComponent.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Player/Component/TerLockOnTarget.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/TerPlayerController.h"
#include "UI/TargetInfo/TerTargetInfoMessages.h"
#include "UI/TargetInfo/TerTargetInfoProvider.h"
#include "UI/TargetInfo/TerTargetInfoTags.h"
#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

namespace TerLockOnComponentPrivate
{
	const FVector2D AcquireScreenCenter(0.5, 0.5);
	const double MaxAcquireScreenCenterDistance = AcquireScreenCenter.Size();
}

UTerLockOnComponent::UTerLockOnComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

	LockOnCameraModeClass = UTerCameraMode_LockOn::StaticClass();
}

void UTerLockOnComponent::InitializeLookInput(UEnhancedInputComponent* InputComponent,
	const UInputAction* MouseAction, const UInputAction* GamepadAction)
{
	LookInputComponent = InputComponent;
	MouseLookAction = MouseAction;
	GamepadLookAction = GamepadAction;
	ResetSwitchInput();
}

void UTerLockOnComponent::ResetSwitchInput()
{
	MouseLookSamples.Reset();
	NextMouseSwitchTime = 0.0;
	bGamepadSwitchArmed = false;
}

void UTerLockOnComponent::UpdateSwitchInput()
{
	const UEnhancedInputComponent* InputComponent = LookInputComponent.Get();
	const APlayerController* Controller = GetOwningPlayerController();
	const ATerPlayerController* TerController = Cast<ATerPlayerController>(Controller);
	if (!InputComponent || !Controller || InputComponent->GetOwner() != Controller || !Controller->IsLocalController()
		|| !Controller->InputEnabled() || Controller->IsLookInputIgnored()
		|| (TerController && (TerController->IsAimingSugetPing() || TerController->IsSugetCommandWheelOpen())))
	{
		ResetSwitchInput();
		return;
	}

	const FVector2D GamepadInput = GamepadLookAction
		? InputComponent->GetBoundActionValue(GamepadLookAction).Get<FVector2D>() : FVector2D::ZeroVector;
	const double GamepadMagnitude = GamepadInput.Size();
	const float SwitchThreshold = FMath::Max(GamepadSwitchThreshold, UE_SMALL_NUMBER);
	const float RearmThreshold = FMath::Clamp(GamepadRearmThreshold, 0.0f, SwitchThreshold);
	if (GamepadMagnitude < RearmThreshold || GamepadMagnitude == 0.0)
	{
		bGamepadSwitchArmed = true;
	}
	if (bGamepadSwitchArmed && GamepadMagnitude > SwitchThreshold)
	{
		bGamepadSwitchArmed = false;
		// Match the former camera caller: yaw right, pitch up -> screen right, down.
		RequestSwitchLockOnTarget(FVector2D(GamepadInput.X, -GamepadInput.Y));
		MouseLookSamples.Reset();
		return;
	}

	const UTerGameUserSettings* Settings = Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings());
	if (!Settings || Settings->GetLockOnMouseSwitchMode() != ETerLockOnMouseSwitchMode::MouseMove)
	{
		MouseLookSamples.Reset();
		return;
	}

	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Now < NextMouseSwitchTime)
	{
		MouseLookSamples.Reset();
		return;
	}

	const double Window = FMath::Max(MouseAccumulationWindow, UE_SMALL_NUMBER);
	int32 ExpiredCount = 0;
	while (ExpiredCount < MouseLookSamples.Num() && Now - MouseLookSamples[ExpiredCount].Time >= Window)
	{
		++ExpiredCount;
	}
	if (ExpiredCount > 0)
	{
		MouseLookSamples.RemoveAt(0, ExpiredCount, EAllowShrinking::No);
	}
	const FVector2D MouseInput = MouseLookAction
		? InputComponent->GetBoundActionValue(MouseLookAction).Get<FVector2D>() : FVector2D::ZeroVector;
	if (!MouseInput.IsNearlyZero())
	{
		MouseLookSamples.Add({Now, MouseInput});
	}
	FVector2D AccumulatedInput = FVector2D::ZeroVector;
	for (const FMouseLookSample& Sample : MouseLookSamples)
	{
		AccumulatedInput += Sample.Input;
	}
	if (AccumulatedInput.Size() > FMath::Max(MouseSwitchThreshold, UE_SMALL_NUMBER))
	{
		NextMouseSwitchTime = Now + FMath::Max(MouseSwitchCooldown, 0.0f);
		MouseLookSamples.Reset();
		// Mouse look Y already matches screen Y (positive down); do not apply the stick pitch conversion.
		RequestSwitchLockOnTarget(AccumulatedInput);
	}
}

void UTerLockOnComponent::BeginPlay()
{
	Super::BeginPlay();
	if (APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		OwnerPawn->ReceiveControllerChangedDelegate.AddUniqueDynamic(
			this, &ThisClass::HandleOwnerControllerChanged);
		HandleOwnerControllerChanged(OwnerPawn, nullptr, OwnerPawn->GetController());
	}
}

void UTerLockOnComponent::ToggleLockOn()
{
	if (IsLockedOn())
	{
		EndLockOn();
	}
	else
	{
		StartLockOn();
	}
}

bool UTerLockOnComponent::StartLockOn()
{
	return StartLockOnTarget(FindBestTarget());
}

bool UTerLockOnComponent::StartLockOnTarget(AActor* NewTarget)
{
	const AActor* Owner = GetOwner();
	if (!IsLockOnCandidate(NewTarget) || !Owner
		|| FVector::DistSquared(Owner->GetActorLocation(), NewTarget->GetActorLocation()) > FMath::Square(SearchRadius))
	{
		return false;
	}

	if (!IsTargetPointVisible(NewTarget, GetTargetPoint(NewTarget)))
	{
		return false;
	}

	if (GetLockOnTarget() == NewTarget)
	{
		return true;
	}

	if (!IsLockedOn())
	{
		LockOnList.Reset();

		FVector CameraLocation;
		FRotator CameraRotation;
		// The visibility check above requires an owning player controller.
		GetOwningPlayerController()->GetPlayerViewPoint(CameraLocation, CameraRotation);
		LockOnListReferenceYaw = CameraRotation.Yaw;
		LockOnList = GatherNewLockOnListEntries(Owner->GetActorLocation());
	}

	SetLockOnTarget(NewTarget);

	if (UTerCameraComponent* CameraComponent = UTerCameraComponent::FindCameraComponent(GetOwner()))
	{
		CameraComponent->RemoveCameraRequest(LockOnCameraRequest);
		LockOnCameraRequest = CameraComponent->PushCameraRequest(
			LockOnCameraModeClass, TerCameraTags::Request_LockOn);
	}

	OffScreenTime = 0.0f;
	ResetSwitchInput();
	SetComponentTickEnabled(true);
	return true;
}

void UTerLockOnComponent::EndLockOn()
{
	if (UTerCameraComponent* CameraComponent = UTerCameraComponent::FindCameraComponent(GetOwner()))
	{
		CameraComponent->RemoveCameraRequest(LockOnCameraRequest);
	}
	LockOnCameraRequest.Reset();

	SetComponentTickEnabled(false);
	ResetSwitchInput();
	LockOnList.Reset();
	SetLockOnTarget(nullptr);
}

bool UTerLockOnComponent::GetLockOnTargetLocation(FVector& OutLocation) const
{
	const AActor* Target = LockOnTarget.Get();
	const ITerLockOnTarget* LockOnTargetInterface = Cast<ITerLockOnTarget>(Target);
	if (!IsValid(Target) || !LockOnTargetInterface
		|| !LockOnTargetInterface->TryGetLockOnLocation(OutLocation))
	{
		return false;
	}
	FVector PointLocation;
	if (!LockOnPointId.IsNone()
		&& LockOnTargetInterface->TryGetLockOnPointLocation(LockOnPointId, PointLocation))
	{
		OutLocation = PointLocation;
	}
	return true;
}

FName UTerLockOnComponent::GetLockOnPointId() const
{
	const AActor* Target = LockOnTarget.Get();
	const ITerLockOnTarget* TargetInterface = Cast<ITerLockOnTarget>(Target);
	FVector Location;
	return IsValid(Target) && TargetInterface && !LockOnPointId.IsNone()
		&& TargetInterface->TryGetLockOnLocation(Location)
		&& TargetInterface->TryGetLockOnPointLocation(LockOnPointId, Location)
		? LockOnPointId : NAME_None;
}

void UTerLockOnComponent::NormalizeLockOnPoint()
{
	const FName PreviousPoint = LockOnPointId;
	LockOnPointId = GetLockOnPointId();
	if (PreviousPoint != LockOnPointId)
	{
		BroadcastTargetChanged(PresentationPlayerController.Get(), LockOnTarget.Get());
	}
}

bool UTerLockOnComponent::RequestSwitchLockOnTarget(const FVector2D& ScreenDirection)
{
	const ATerPlayerController* Controller = Cast<ATerPlayerController>(GetOwningPlayerController());
	if (Controller && (Controller->IsAimingSugetPing() || Controller->IsSugetCommandWheelOpen())) return false;
	const AActor* CurrentTarget = LockOnTarget.Get();
	const FVector2D Direction = ScreenDirection.GetSafeNormal();
	const AActor* Owner = GetOwner();
	if (!CurrentTarget || !Owner || Direction.IsNearlyZero())
	{
		return false;
	}
	NormalizeLockOnPoint();

	FVector2D CurrentScreenPosition;
	FVector2D ViewportSize;
	FVector CurrentLocation;
	if (!GetLockOnTargetLocation(CurrentLocation)
		|| !ProjectToScreen(CurrentLocation, CurrentScreenPosition, ViewportSize))
	{
		return false;
	}

	const float MinAlignment = FMath::Cos(FMath::DegreesToRadians(SwitchMaxAngle));
	AActor* BestTarget = nullptr;
	FName BestPointId;
	double BestScore = TNumericLimits<double>::Max();

	// Lock-on candidates must be Pawns; non-Pawn interface implementers are excluded.
	for (APawn* Candidate : TActorRange<APawn>(GetWorld()))
	{
		if (!IsLockOnCandidate(Candidate)
			|| FVector::Dist(Owner->GetActorLocation(), Candidate->GetActorLocation()) > SearchRadius)
		{
			continue;
		}

		const ITerLockOnTarget* TargetInterface = Cast<ITerLockOnTarget>(Candidate);
		auto ConsiderPoint = [&](FName PointId, const FVector& Location)
		{
			if (Candidate == CurrentTarget && PointId == LockOnPointId)
			{
				return;
			}

			FVector2D CandidateScreenPosition;
			if (!ProjectToScreen(Location, CandidateScreenPosition, ViewportSize))
			{
				return;
			}

			const FVector2D Normalized = CandidateScreenPosition / ViewportSize;
			if (Normalized.X < AcquireScreenMargin || Normalized.X > 1.0 - AcquireScreenMargin
				|| Normalized.Y < AcquireScreenMargin || Normalized.Y > 1.0 - AcquireScreenMargin)
			{
				return;
			}

			const FVector2D Offset = CandidateScreenPosition - CurrentScreenPosition;
			const double Alignment = Offset.GetSafeNormal() | Direction;
			if (Alignment <= 0.0 || Alignment < MinAlignment)
			{
				return;
			}

			// Preserve the existing screen distance/direction score across actors and points.
			const double Score = Offset.Size() / Alignment;
			if (Score < BestScore && IsTargetPointVisible(Candidate, Location))
			{
				BestScore = Score;
				BestTarget = Candidate;
				BestPointId = PointId;
			}
		};
		ConsiderPoint(NAME_None, GetTargetPoint(Candidate));
		for (const FTerLockOnPointDefinition& Point : TargetInterface->GetLockOnPoints())
		{
			FVector Location;
			if (!Point.PointId.IsNone()
				&& TargetInterface->TryGetLockOnPointLocation(Point.PointId, Location))
			{
				ConsiderPoint(Point.PointId, Location);
			}
		}
	}

	if (!BestTarget)
	{
		return false;
	}

	SetLockOnSelection(BestTarget, BestPointId);
	OffScreenTime = 0.0f;
	return true;
}

bool UTerLockOnComponent::RequestCycleLockOnTarget(int32 Step)
{
	const ATerPlayerController* Controller = Cast<ATerPlayerController>(GetOwningPlayerController());
	if (Controller && (Controller->IsAimingSugetPing() || Controller->IsSugetCommandWheelOpen()))
	{
		return false;
	}

	const AActor* Owner = GetOwner();
	if (!LockOnTarget.IsValid() || !Owner || Step == 0)
	{
		return false;
	}
	NormalizeLockOnPoint();

	// Normalization can broadcast a target change before the wheel input continues.
	AActor* CurrentTarget = LockOnTarget.Get();
	if (!CurrentTarget)
	{
		return false;
	}
	const FName CurrentPointId = LockOnPointId;

	LockOnList.RemoveAll([this, CurrentTarget](const FLockOnListEntry& Entry)
	{
		const AActor* Actor = Entry.Actor.Get();
		return Actor != CurrentTarget && !IsLockOnCandidate(Actor);
	});

	const FVector OwnerLocation = Owner->GetActorLocation();
	for (const FLockOnListEntry& Entry : GatherNewLockOnListEntries(OwnerLocation))
	{
		InsertLockOnListEntry(Entry);
	}
	EnsureLockOnListContains(CurrentTarget);

	struct FCycleSlot
	{
		AActor* Actor;
		FName PointId;
		FVector Location;
	};
	TArray<FCycleSlot, TInlineAllocator<16>> Slots;
	for (const FLockOnListEntry& Entry : LockOnList)
	{
		AActor* Actor = Entry.Actor.Get();
		if (!Actor)
		{
			continue;
		}

		Slots.Add({Actor, NAME_None, GetTargetPoint(Actor)});
		if (const ITerLockOnTarget* Target = Cast<ITerLockOnTarget>(Actor))
		{
			for (const FTerLockOnPointDefinition& Point : Target->GetLockOnPoints())
			{
				FVector Location;
				if (!Point.PointId.IsNone() && Target->TryGetLockOnPointLocation(Point.PointId, Location))
				{
					Slots.Add({Actor, Point.PointId, Location});
				}
			}
		}
	}

	const int32 Direction = Step > 0 ? 1 : -1;
	const int32 SlotCount = Slots.Num();
	int32 SlotIndex = Slots.IndexOfByPredicate([CurrentTarget, CurrentPointId](const FCycleSlot& Slot)
	{
		return Slot.Actor == CurrentTarget && Slot.PointId == CurrentPointId;
	});

	int32 SlotsToCheck = SlotCount - 1;
	if (SlotIndex != INDEX_NONE)
	{
		SlotIndex = (SlotIndex + Direction + SlotCount) % SlotCount;
	}
	else
	{
		SlotIndex = Slots.IndexOfByPredicate([CurrentTarget](const FCycleSlot& Slot)
		{
			return Slot.Actor == CurrentTarget && Slot.PointId.IsNone();
		});
		SlotsToCheck = SlotCount;
	}
	if (SlotIndex == INDEX_NONE)
	{
		return false;
	}

	for (int32 CheckedSlots = 0; CheckedSlots < SlotsToCheck; ++CheckedSlots)
	{
		const FCycleSlot& Slot = Slots[SlotIndex];
		SlotIndex = (SlotIndex + Direction + SlotCount) % SlotCount;

		if ((Slot.Actor == CurrentTarget && Slot.PointId == CurrentPointId) || !IsLockOnCandidate(Slot.Actor))
		{
			continue;
		}

		const double Distance = FVector::Dist(OwnerLocation, Slot.Actor->GetActorLocation());
		if (Distance > SearchRadius
			|| !IsPointInAcquireRange(Slot.Location, Distance)
			|| !IsTargetPointVisible(Slot.Actor, Slot.Location))
		{
			continue;
		}

		SetLockOnSelection(Slot.Actor, Slot.PointId);
		OffScreenTime = 0.0f;
		return true;
	}

	return false;
}

void UTerLockOnComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const AActor* Target = LockOnTarget.Get();
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		EndLockOn();
		return;
	}

	bool bReacquiredTarget = false;
	if (!Target || !IsLockOnCandidate(Target))
	{
		AActor* NewTarget = FindBestTarget();
		if (!NewTarget)
		{
			EndLockOn();
			return;
		}
		SetLockOnSelection(NewTarget, NAME_None);
		OffScreenTime = 0.0f;
		ResetSwitchInput();
		Target = LockOnTarget.Get();
		bReacquiredTarget = true;
	}
	if (!Target || FVector::Dist(Owner->GetActorLocation(), Target->GetActorLocation()) > BreakDistance)
	{
		EndLockOn();
		return;
	}

	NormalizeLockOnPoint();
	if (!bReacquiredTarget)
	{
		UpdateSwitchInput();
	}
	// Switching may change the target used by the off-screen release check below.
	Target = LockOnTarget.Get();
	if (!Target)
	{
		EndLockOn();
		return;
	}
	const ATerPlayerController* Controller = Cast<ATerPlayerController>(GetOwningPlayerController());
	if (Controller && Controller->IsAimingSugetPing())
	{
		OffScreenTime = 0.0f;
		return;
	}

	FVector2D ScreenPosition;
	FVector2D ViewportSize;
	FVector TargetLocation;
	const bool bOnScreen = GetLockOnTargetLocation(TargetLocation)
		&& ProjectToScreen(TargetLocation, ScreenPosition, ViewportSize)
		&& ScreenPosition.X >= 0.0 && ScreenPosition.X <= ViewportSize.X
		&& ScreenPosition.Y >= 0.0 && ScreenPosition.Y <= ViewportSize.Y;

	OffScreenTime = bOnScreen ? 0.0f : OffScreenTime + DeltaTime;
	if (OffScreenTime > OffScreenReleaseTime)
	{
		EndLockOn();
	}
}

void UTerLockOnComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EndLockOn();
	StopLockOnHighlight();
	if (APawn* OwnerPawn = Cast<APawn>(GetOwner()))
	{
		OwnerPawn->ReceiveControllerChangedDelegate.RemoveDynamic(
			this, &ThisClass::HandleOwnerControllerChanged);
	}
	EntryCompletedListener.Unregister();
	PresentationPlayerController.Reset();

	Super::EndPlay(EndPlayReason);
}

bool UTerLockOnComponent::IsLockOnCandidate(const AActor* Actor) const
{
	if (!IsValid(Actor) || Actor == GetOwner()
		|| !Actor->GetClass()->ImplementsInterface(UTerLockOnTarget::StaticClass()))
	{
		return false;
	}
	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor);
	if (ASC && ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return false;
	}
	FVector Location;
	return Cast<ITerLockOnTarget>(Actor)->TryGetLockOnLocation(Location);
}

FVector UTerLockOnComponent::GetTargetPoint(const AActor* Actor) const
{
	FVector Location = Actor ? Actor->GetActorLocation() : FVector::ZeroVector;
	if (const ITerLockOnTarget* Target = Cast<ITerLockOnTarget>(Actor))
	{
		Target->TryGetLockOnLocation(Location);
	}
	return Location;
}

APlayerController* UTerLockOnComponent::GetOwningPlayerController() const
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	return OwnerPawn ? OwnerPawn->GetController<APlayerController>() : nullptr;
}

void UTerLockOnComponent::SetPresentationOwner(APlayerController* NewPlayerController)
{
	if (NewPlayerController && !NewPlayerController->IsLocalController())
	{
		NewPlayerController = nullptr;
	}
	APlayerController* PreviousPlayerController = PresentationPlayerController.Get();
	if (PreviousPlayerController == NewPlayerController)
	{
		return;
	}
	if (PreviousPlayerController)
	{
		BroadcastTargetChanged(PreviousPlayerController, nullptr);
	}
	EntryCompletedListener.Unregister();
	PresentationPlayerController = NewPlayerController;
	if (!NewPlayerController || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	EntryCompletedListener = UGameplayMessageSubsystem::Get(this)
		.RegisterListener<FTerLockOnEntryCompletedMessage>(
			TerTargetInfoTags::Message_LockOn_EntryCompleted,
			this, &ThisClass::HandleEntryCompletedMessage);
	BroadcastTargetChanged(NewPlayerController, LockOnTarget.Get());
}

void UTerLockOnComponent::BroadcastTargetChanged(APlayerController* PlayerController,
	AActor* Target)
{
	if (!PlayerController || !PlayerController->IsLocalController()
		|| !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	FTerLockOnTargetChangedMessage Message;
	Message.PlayerController = PlayerController;
	Message.TargetActor = Target;
	if (IsValid(Target))
	{
		Message.TargetViewModel = TargetViewModel;
		Message.bHasCompletedEntry = HasCompletedLockOnEntry(Target);

		if (const ITerLockOnTarget* TargetInterface = Cast<ITerLockOnTarget>(Target))
		{
			for (const FTerLockOnPointDefinition& Point : TargetInterface->GetLockOnPoints())
			{
				if (Point.PointId == LockOnPointId)
				{
					Message.SelectedArmorEntryId = Point.ArmorEntryId;
					break;
				}
			}
		}
	}
	if (!IsValid(Target) || Message.bHasCompletedEntry)
	{
		StopLockOnHighlight();
	}
	else if (!bHighlightingEntry || HighlightTarget.Get() != Target)
	{
		StartLockOnHighlight(Message.SelectedArmorEntryId, true);
	}
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(
		TerTargetInfoTags::Message_LockOn_TargetChanged, Message);
}

// --- 로컬 락온 화면 효과 -----------------------------

void UTerLockOnComponent::StartLockOnHighlight(FName ArmorEntryId, bool bEntry)
{
	StopLockOnHighlight();
	HighlightArmorEntry = ArmorEntryId;
	bHighlightingEntry = bEntry;
	HighlightTarget = LockOnTarget;
	HighlightStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;

	FTerScreenEffectRequest Request;
	Request.EntryTag = TerCameraTags::ScreenEffect_Player_LockOn;
	Request.Instigator = LockOnTarget.Get();
	Request.Target = Cast<APawn>(GetOwner());
	LockOnHighlightHandle = UTerScreenEffectFunctions::PlayScreenEffect(Request);
}

void UTerLockOnComponent::StopLockOnHighlight()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ArmorFocusHighlightFallbackTimer);
	}
	UTerScreenEffectFunctions::StopScreenEffect(LockOnHighlightHandle);
	LockOnHighlightHandle = {};
	HighlightTarget.Reset();
	HighlightArmorEntry = NAME_None;
	HighlightEndTime = -1.0;
	bHighlightingEntry = false;
}

void UTerLockOnComponent::SetLockOnHighlightRemaining(AActor* Target, float Remaining)
{
	if (Target && Target == LockOnTarget.Get() && bHighlightingEntry && GetWorld())
	{
		const double EndTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.0f, Remaining);
		HighlightEndTime = HighlightEndTime < 0.0 ? EndTime : FMath::Min(HighlightEndTime, EndTime);
	}
}

void UTerLockOnComponent::StartArmorFocusHighlight(FName ArmorEntryId, float Duration)
{
	if (ArmorEntryId.IsNone() || !IsLockOnComplete() || !GetWorld() || Duration <= 0.0f) return;
	StartLockOnHighlight(ArmorEntryId, false);
	HighlightEndTime = HighlightStartTime + Duration;
	// UI의 합류 이벤트가 오면 즉시 취소되는 단발 안전 타이머.
	GetWorld()->GetTimerManager().SetTimer(ArmorFocusHighlightFallbackTimer,
		this, &ThisClass::StopLockOnHighlight, Duration, false);
}

void UTerLockOnComponent::FinishArmorFocusHighlight(FName ArmorEntryId)
{
	if (!bHighlightingEntry && HighlightArmorEntry == ArmorEntryId)
	{
		StopLockOnHighlight();
	}
}

float UTerLockOnComponent::GetHighlightRemainingTime() const
{
	return HighlightEndTime >= 0.0 && GetWorld()
		? static_cast<float>(HighlightEndTime - GetWorld()->GetTimeSeconds()) : MAX_flt;
}

float UTerLockOnComponent::GetHighlightElapsedTime() const
{
	return GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds() - HighlightStartTime) : 0.0f;
}

bool UTerLockOnComponent::IsArmorFocusHighlightActive(FName ArmorEntryId) const
{
	return !bHighlightingEntry && !ArmorEntryId.IsNone() && HighlightArmorEntry == ArmorEntryId
		&& HighlightTarget.IsValid() && HighlightTarget == LockOnTarget && GetHighlightRemainingTime() > 0.0f;
}

void UTerLockOnComponent::HandleEntryCompletedMessage(FGameplayTag,
	const FTerLockOnEntryCompletedMessage& Message)
{
	if (Message.PlayerController == PresentationPlayerController.Get())
	{
		CompleteLockOnEntry(Message.TargetActor);
	}
}

void UTerLockOnComponent::HandleOwnerControllerChanged(APawn* Pawn,
	AController*, AController* NewController)
{
	if (Pawn != GetOwner())
	{
		return;
	}
	SetPresentationOwner(Cast<APlayerController>(NewController));
	ResetSwitchInput();
}

bool UTerLockOnComponent::ProjectToScreen(const FVector& WorldLocation, FVector2D& OutScreenPosition, FVector2D& OutViewportSize) const
{
	const APlayerController* PlayerController = GetOwningPlayerController();
	if (!PlayerController || !PlayerController->ProjectWorldLocationToScreen(WorldLocation, OutScreenPosition, true))
	{
		return false;
	}

	int32 ViewportX = 0;
	int32 ViewportY = 0;
	PlayerController->GetViewportSize(ViewportX, ViewportY);
	OutViewportSize = FVector2D(ViewportX, ViewportY);
	return ViewportX > 0 && ViewportY > 0;
}

bool UTerLockOnComponent::IsTargetPointVisible(const AActor* Target, const FVector& TargetLocation) const
{
	const APlayerController* PlayerController = GetOwningPlayerController();
	const UWorld* World = GetWorld();
	if (!IsValid(Target) || !PlayerController || !World)
	{
		return false;
	}

	FVector CameraLocation;
	FRotator CameraRotation;
	PlayerController->GetPlayerViewPoint(CameraLocation, CameraRotation);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerLockOnVisibility), true, GetOwner());
	QueryParams.AddIgnoredActor(Target);
	return !World->LineTraceTestByChannel(CameraLocation, TargetLocation, ECC_Visibility, QueryParams);
}

bool UTerLockOnComponent::IsPointInAcquireRange(const FVector& Location, double Distance,
	double* OutScreenCenterDistance) const
{
	FVector2D ScreenPosition;
	FVector2D ViewportSize;
	const bool bProjected = ProjectToScreen(Location, ScreenPosition, ViewportSize);
	const FVector2D Normalized = bProjected ? ScreenPosition / ViewportSize : FVector2D::ZeroVector;
	const bool bWithinScreenMargin = bProjected
		&& Normalized.X >= AcquireScreenMargin && Normalized.X <= 1.0 - AcquireScreenMargin
		&& Normalized.Y >= AcquireScreenMargin && Normalized.Y <= 1.0 - AcquireScreenMargin;
	if (!bWithinScreenMargin && Distance > OffScreenAcquireRadius)
	{
		return false;
	}

	if (OutScreenCenterDistance)
	{
		*OutScreenCenterDistance = bWithinScreenMargin
			? FVector2D::Distance(Normalized, TerLockOnComponentPrivate::AcquireScreenCenter)
			: TerLockOnComponentPrivate::MaxAcquireScreenCenterDistance;
	}
	return true;
}

TArray<UTerLockOnComponent::FLockOnListEntry> UTerLockOnComponent::GatherNewLockOnListEntries(
	const FVector& OwnerLocation) const
{
	TArray<FLockOnListEntry> NewEntries;
	for (APawn* Candidate : TActorRange<APawn>(GetWorld()))
	{
		if (ContainsLockOnListActor(Candidate) || !IsLockOnCandidate(Candidate))
		{
			continue;
		}

		const double Distance = FVector::Dist(OwnerLocation, Candidate->GetActorLocation());
		if (Distance > SearchRadius)
		{
			continue;
		}

		const FVector Location = GetTargetPoint(Candidate);
		if (IsPointInAcquireRange(Location, Distance) && IsTargetPointVisible(Candidate, Location))
		{
			NewEntries.Add({Candidate, GetLockOnListSortAngle(OwnerLocation, *Candidate)});
		}
	}

	NewEntries.Sort([](const FLockOnListEntry& A, const FLockOnListEntry& B)
	{
		if (A.SortAngle != B.SortAngle)
		{
			return A.SortAngle < B.SortAngle;
		}
		return A.Actor->GetPathName() < B.Actor->GetPathName();
	});
	return NewEntries;
}

bool UTerLockOnComponent::ContainsLockOnListActor(const AActor* Actor) const
{
	return LockOnList.ContainsByPredicate([Actor](const FLockOnListEntry& Entry)
	{
		return Entry.Actor.Get() == Actor;
	});
}

double UTerLockOnComponent::GetLockOnListSortAngle(const FVector& OwnerLocation, const AActor& Actor) const
{
	const double ActorYaw = (Actor.GetActorLocation() - OwnerLocation).Rotation().Yaw;
	return FMath::FindDeltaAngleDegrees(LockOnListReferenceYaw, ActorYaw);
}

void UTerLockOnComponent::InsertLockOnListEntry(const FLockOnListEntry& Entry)
{
	// Place new entries after existing entries with the same angle.
	const int32 InsertIndex = LockOnList.IndexOfByPredicate([&Entry](const FLockOnListEntry& Existing)
	{
		return Existing.SortAngle > Entry.SortAngle;
	});
	LockOnList.Insert(Entry, InsertIndex == INDEX_NONE ? LockOnList.Num() : InsertIndex);
}

void UTerLockOnComponent::EnsureLockOnListContains(AActor* Actor)
{
	const AActor* Owner = GetOwner();
	if (!Owner || !IsValid(Actor) || ContainsLockOnListActor(Actor))
	{
		return;
	}

	const double SortAngle = GetLockOnListSortAngle(Owner->GetActorLocation(), *Actor);
	InsertLockOnListEntry({Actor, SortAngle});
}

AActor* UTerLockOnComponent::FindBestTarget() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return nullptr;
	}

	AActor* BestTarget = nullptr;
	double BestScore = TNumericLimits<double>::Max();
	double BestScreenCenterDistance = TNumericLimits<double>::Max();

	const FVector OwnerLocation = Owner->GetActorLocation();
	const double DistanceWeight = FMath::Clamp(AutoTargetDistanceWeight, 0.0f, 1.0f);
	const double ScreenCenterWeight = 1.0 - DistanceWeight;
	const double DistanceScorePerCm = SearchRadius > 0.0f ? DistanceWeight / SearchRadius : 0.0;

	// Lock-on candidates must be Pawns; non-Pawn interface implementers are excluded.
	for (APawn* Candidate : TActorRange<APawn>(GetWorld()))
	{
		if (!IsLockOnCandidate(Candidate))
		{
			continue;
		}

		const double Distance = FVector::Dist(OwnerLocation, Candidate->GetActorLocation());
		if (Distance > SearchRadius)
		{
			continue;
		}

		const double WeightedDistance = Distance * DistanceScorePerCm;
		if (WeightedDistance > BestScore)
		{
			continue;
		}

		const FVector TargetLocation = GetTargetPoint(Candidate);
		double ScreenCenterDistance = 0.0;
		if (!IsPointInAcquireRange(TargetLocation, Distance, &ScreenCenterDistance))
		{
			continue;
		}

		const double Score = WeightedDistance
			+ ScreenCenterWeight * (ScreenCenterDistance / TerLockOnComponentPrivate::MaxAcquireScreenCenterDistance);
		const bool bIsBetterTarget = Score < BestScore
			|| (Score == BestScore && ScreenCenterDistance < BestScreenCenterDistance);
		if (bIsBetterTarget && IsTargetPointVisible(Candidate, TargetLocation))
		{
			BestScore = Score;
			BestScreenCenterDistance = ScreenCenterDistance;
			BestTarget = Candidate;
		}
	}

	return BestTarget;
}

void UTerLockOnComponent::SetLockOnTarget(AActor* NewTarget)
{
	SetLockOnSelection(NewTarget, NAME_None);
}

void UTerLockOnComponent::SetLockOnSelection(AActor* NewTarget, FName PointId)
{
	if (!LockOnTarget.IsStale() && LockOnTarget.Get() == NewTarget)
	{
		const FName PreviousPoint = LockOnPointId;
		LockOnPointId = NewTarget ? PointId : NAME_None;
		if (PreviousPoint != LockOnPointId)
		{
			BroadcastTargetChanged(PresentationPlayerController.Get(), NewTarget);
		}
		return;
	}

	LockOnTarget = NewTarget;
	LockOnPointId = NewTarget ? PointId : NAME_None;
	EnsureLockOnListContains(NewTarget);

	if (!NewTarget)
	{
		LastTargetViewModel = TargetViewModel;
		TargetViewModel = nullptr;
	}
	else if (UTerTargetInfoViewModel* PreviousViewModel = LastTargetViewModel.Get();
		PreviousViewModel && PreviousViewModel->GetTargetActor() == NewTarget)
	{
		TargetViewModel = PreviousViewModel;
		LastTargetViewModel.Reset();
	}
	else
	{
		LastTargetViewModel.Reset();
		TargetViewModel = nullptr;
		if (ITerTargetInfoProvider* Provider = Cast<ITerTargetInfoProvider>(NewTarget))
		{
			TargetViewModel = Provider->CreateTargetInfoViewModel(this);
		}
	}
	for (auto It = CompletedLockOnTargets.CreateIterator(); It; ++It)
	{
		if (!It->IsValid()) It.RemoveCurrent();
	}
	if (IsValid(NewTarget))
	{
		FGameplayEventData Event;
		Event.Target = NewTarget;
		Event.Instigator = GetOwner();
		UTerPlayerEventLibrary::SendPlayerGameplayEvent(GetOwner(), TerPlayerEventTags::LockOn_Started, Event);
		if (LockOnTarget.Get() != NewTarget)
		{
			return;
		}
	}
	BroadcastTargetChanged(PresentationPlayerController.Get(), NewTarget);
	if (LockOnTarget.Get() == NewTarget && HasCompletedLockOnEntry(NewTarget))
	{
		OnLockOnCompleted.Broadcast(NewTarget);
	}
}

bool UTerLockOnComponent::CalculateTargetWorldBounds(const AActor* Target,
	const TArray<TWeakObjectPtr<UMeshComponent>>& TrackedMeshes, FVector& Min, FVector& Max)
{
	FBox Bounds(ForceInit);
	if (IsValid(Target) && !Target->IsHidden())
	{
		for (const TWeakObjectPtr<UMeshComponent>& MeshPtr : TrackedMeshes)
		{
			const UMeshComponent* Mesh = MeshPtr.Get();
			if (Mesh && Mesh->GetOwner() == Target && Mesh->IsRegistered()
				&& Mesh->IsVisible() && !Mesh->bHiddenInGame)
			{
				Bounds += Mesh->Bounds.GetBox();
			}
		}
	}
	Min = Bounds.IsValid ? Bounds.Min : FVector::ZeroVector;
	Max = Bounds.IsValid ? Bounds.Max : FVector::ZeroVector;
	return Bounds.IsValid != 0;
}

bool UTerLockOnComponent::CalculateArmorWorldBounds(const AActor* Target,
	const TArray<TWeakObjectPtr<UMeshComponent>>& TrackedMeshes,
	const UBossArmorComponent* ArmorComponent, const FName EntryId, FVector& Min, FVector& Max)
{
	if (!Target || !ArmorComponent)
	{
		Min = Max = FVector::ZeroVector;
		return false;
	}
	FBossArmorEntryRuntimeView EntryView;
	if (!ArmorComponent->GetArmorEntryRuntimeView(EntryId, EntryView))
	{
		Min = Max = FVector::ZeroVector;
		return false;
	}
	if (EntryView.bGlobal)
	{
		return CalculateTargetWorldBounds(Target, TrackedMeshes, Min, Max);
	}
	FBox Bounds(ForceInit);
	for (const TWeakObjectPtr<UAIHurtboxComponent>& HurtBoxPtr : EntryView.HurtBoxes)
	{
		const UAIHurtboxComponent* HurtBox = HurtBoxPtr.Get();
		if (HurtBox && HurtBox->GetOwner() == Target && HurtBox->IsRegistered())
		{
			Bounds += HurtBox->Bounds.GetBox();
		}
	}
	Min = Bounds.IsValid ? Bounds.Min : FVector::ZeroVector;
	Max = Bounds.IsValid ? Bounds.Max : FVector::ZeroVector;
	return Bounds.IsValid != 0;
}

bool UTerLockOnComponent::CalculateArmorLeaderWorldLocation(const AActor* Target,
	const UBossArmorComponent* ArmorComponent, const FName EntryId, FVector& OutLocation)
{
	OutLocation = FVector::ZeroVector;
	if (!Target || !ArmorComponent)
	{
		return false;
	}

	FBossArmorEntryRuntimeView EntryView;
	if (!ArmorComponent->GetArmorEntryRuntimeView(EntryId, EntryView)
		|| EntryView.HUDLeaderSocketName.IsNone())
	{
		return false;
	}

	const ACharacter* Character = Cast<ACharacter>(Target);
	const USkeletalMeshComponent* MainMesh = Character ? Character->GetMesh() : nullptr;
	if (!MainMesh || !MainMesh->DoesSocketExist(EntryView.HUDLeaderSocketName))
	{
		return false;
	}

	OutLocation = MainMesh->GetSocketLocation(EntryView.HUDLeaderSocketName);
	return true;
}

bool UTerLockOnComponent::HasCompletedLockOnEntry(AActor* Target) const
{
	return IsValid(Target) && CompletedLockOnTargets.Contains(TWeakObjectPtr<AActor>(Target));
}

void UTerLockOnComponent::CompleteLockOnEntry(AActor* Target)
{
	if (!IsValid(Target) || LockOnTarget.Get() != Target || HasCompletedLockOnEntry(Target)) return;
	// 해제나 교체로 끊긴 연출은 등록하지 않는다. HUD의 완료 시점에서만 기록한다.
	CompletedLockOnTargets.Add(Target);
	if (bHighlightingEntry) StopLockOnHighlight();
	OnLockOnCompleted.Broadcast(Target);
}
