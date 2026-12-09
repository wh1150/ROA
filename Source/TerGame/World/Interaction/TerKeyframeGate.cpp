#include "World/Interaction/TerKeyframeGate.h"

#include "Algo/BinarySearch.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Interaction/TerInteractableActor.h"
#include "Interaction/Action/TerInteractionAction_SetActive.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Physics/TerPhysics.h"
#include "Sound/TerSoundCatalogComponent.h"
#include "Sound/TerSoundSubsystem.h"
#include "TerLogChannels.h"

ATerKeyframeGate::ATerKeyframeGate()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SoundCatalogComponent = CreateDefaultSubobject<UTerSoundCatalogComponent>(TEXT("SoundCatalogComponent"));

	ProximityTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("ProximityTrigger"));
	ProximityTrigger->SetupAttachment(GetRootComponent());
	ProximityTrigger->SetRelativeLocation(FVector(0.0, 0.0, 250.0));
	ProximityTrigger->SetBoxExtent(FVector(400.0, 500.0, 250.0));
	ProximityTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ProximityTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	ProximityTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	ProximityTrigger->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Overlap);
	ProximityTrigger->SetGenerateOverlapEvents(true);
	ProximityTrigger->SetCanEverAffectNavigation(false);
	ProximityTrigger->ShapeColor = FColor(80, 220, 120);
}

void ATerKeyframeGate::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildTracks();
	const UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		ApplyPose(bStartOpened ? 1.0f : PreviewAlpha);
	}
}

void ATerKeyframeGate::BeginPlay()
{
	Super::BeginPlay();
	BuildTracks();
	bOpenRequested = bStartOpened;
	TimeAlpha = bStartOpened ? 1.0f : 0.0f;
	PoseProgress = TimeAlpha;
	ApplyPose(PoseProgress);
	// Order each list by the way the pose travels, so markers crossed in one frame fire in sequence.
	OpeningNotifies.StableSort([](const FTerKeyframeGateNotify& A, const FTerKeyframeGateNotify& B)
	{
		return A.Progress < B.Progress;
	});
	ClosingNotifies.StableSort([](const FTerKeyframeGateNotify& A, const FTerKeyframeGateNotify& B)
	{
		return A.Progress > B.Progress;
	});
	RegisterWithButtons();
	TInlineComponentArray<USceneComponent*> Components(this);
	for (USceneComponent* Component : Components)
	{
		if (BeaconRotors.Contains(Component->GetFName()))
		{
			BeaconRotorComponents.Add(Component);
		}
		if (UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(Component); Primitive && BeaconLenses.Contains(Primitive->GetFName()))
		{
			BeaconLensComponents.Add(Primitive);
		}
	}
	SetBeacons(false);
	if (!bOpenOnProximity)
	{
		// Button-driven gates never read the trigger, so skip its overlap work entirely.
		ProximityTrigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return;
	}
	ProximityTrigger->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::OnTriggerBeginOverlap);
	ProximityTrigger->OnComponentEndOverlap.AddDynamic(this, &ThisClass::OnTriggerEndOverlap);
	if (IsPlayerInside())
	{
		OpenGate();
	}
}

void ATerKeyframeGate::RegisterWithButtons()
{
	for (ATerInteractableActor* Button : Buttons)
	{
		if (!IsValid(Button))
		{
			continue;
		}
		bool bRegistered = false;
		for (UTerInteractionAction* Action : Button->GetConfiguredInteractionActions())
		{
			if (UTerInteractionAction_SetActive* SetActive = Cast<UTerInteractionAction_SetActive>(Action))
			{
				SetActive->AddTarget(this);
				bRegistered = true;
			}
		}
		if (!bRegistered)
		{
			UE_LOG(LogTer, Warning, TEXT("Gate %s: button %s has no Set Event Active action; it cannot open this gate."),
				*GetPathName(), *Button->GetPathName());
		}
	}
}

void ATerKeyframeGate::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	++MoveRevision;
	StopMovementEffects();
	Super::EndPlay(EndPlayReason);
}

bool ATerKeyframeGate::IsPlayerInside() const
{
	TArray<AActor*> Overlapping;
	ProximityTrigger->GetOverlappingActors(Overlapping, APawn::StaticClass());
	return Overlapping.ContainsByPredicate([](const AActor* Actor)
	{
		return CastChecked<APawn>(Actor)->IsPlayerControlled();
	});
}

void ATerKeyframeGate::OnTriggerBeginOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool,
	const FHitResult&)
{
	const APawn* Pawn = Cast<APawn>(OtherActor);
	if (bOpenOnProximity && Pawn && Pawn->IsPlayerControlled())
	{
		OpenGate();
	}
}

void ATerKeyframeGate::OnTriggerEndOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32)
{
	const APawn* Pawn = Cast<APawn>(OtherActor);
	// A pawn has several overlapping components; only close once none of the player's remain inside.
	if (bOpenOnProximity && bCloseWhenPlayerLeaves && Pawn && Pawn->IsPlayerControlled() && !IsPlayerInside())
	{
		CloseGate();
	}
}

void ATerKeyframeGate::BuildTracks()
{
	Resolved.Reset();
	StageCount = 0;
	TInlineComponentArray<USceneComponent*> Components(this);
	for (const FTerKeyframeTrack& Track : Tracks)
	{
		const int32 Count = FMath::Min(Track.Locations.Num(), Track.Rotations.Num());
		USceneComponent* const* Found = Components.FindByPredicate([&Track](const USceneComponent* C)
		{
			return C && C->GetFName() == Track.Component;
		});
		if (Count < 2 || !Found)
		{
			continue;
		}
		StageCount = StageCount == 0 ? Count : FMath::Min(StageCount, Count);

		FResolvedTrack& Out = Resolved.AddDefaulted_GetRef();
		Out.Component = *Found;
		FVector PrevEuler = FVector::ZeroVector;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// Unwrap each axis against the previous stage so a step never spins the long way round.
			const FRotator& R = Track.Rotations[Index];
			FVector Euler(R.Roll, R.Pitch, R.Yaw);
			if (Index > 0)
			{
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					Euler[Axis] = PrevEuler[Axis] + FRotator::NormalizeAxis(Euler[Axis] - PrevEuler[Axis]);
				}
			}
			PrevEuler = Euler;
			Out.Location.Points.Add(FInterpCurvePoint<FVector>(Index, Track.Locations[Index], FVector::ZeroVector, FVector::ZeroVector, CIM_CurveAuto));
			Out.Rotation.Points.Add(FInterpCurvePoint<FVector>(Index, Euler, FVector::ZeroVector, FVector::ZeroVector, CIM_CurveAuto));
		}
		Out.Location.AutoSetTangents(0.0f, true);
		Out.Rotation.AutoSetTangents(0.0f, true);
	}
}

float ATerKeyframeGate::TimeToKey(const float Time) const
{
	const int32 LastKey = StageCount - 1;
	bool bValidTimes = StageTimes.Num() == StageCount && FMath::IsNearlyZero(StageTimes[0]) && FMath::IsNearlyEqual(StageTimes.Last(), 1.0f);
	for (int32 Index = 1; bValidTimes && Index < StageTimes.Num(); ++Index)
	{
		bValidTimes = StageTimes[Index] > StageTimes[Index - 1];
	}
	const int32 Stage = bValidTimes
		? FMath::Max(0, Algo::UpperBound(StageTimes, Time) - 1)
		: FMath::FloorToInt(Time * LastKey);
	if (Stage >= LastKey)
	{
		return LastKey;
	}
	const float StageStart = bValidTimes ? StageTimes[Stage] : static_cast<float>(Stage) / LastKey;
	const float StageEnd = bValidTimes ? StageTimes[Stage + 1] : static_cast<float>(Stage + 1) / LastKey;
	const float Local = FMath::Clamp((Time - StageStart) / (StageEnd - StageStart), 0.0f, 1.0f);
	const float Eased = OpenCurve
		? FMath::Clamp(OpenCurve->GetFloatValue(Local), 0.0f, 1.0f)
		: FMath::SmoothStep(0.0f, 1.0f, Local);
	return Stage + Eased;
}

void ATerKeyframeGate::ApplyPose(const float Time)
{
	if (StageCount < 2)
	{
		return;
	}
	const float Key = TimeToKey(FMath::Clamp(Time, 0.0f, 1.0f));
	for (const FResolvedTrack& Track : Resolved)
	{
		if (USceneComponent* Component = Track.Component.Get())
		{
			const FVector Euler = Track.Rotation.Eval(Key, FVector::ZeroVector);
			Component->SetRelativeLocationAndRotation(Track.Location.Eval(Key, FVector::ZeroVector), FRotator(Euler.Y, Euler.Z, Euler.X));
		}
	}
}

namespace
{
	/** The end marker counts only when it lies ahead of the start marker in the moving direction. */
	bool HasEndAhead(const FTerKeyframeGateNotify& Notify, const bool bOpening)
	{
		return Notify.bUseEndProgress
			&& (bOpening ? Notify.EndProgress > Notify.Progress : Notify.EndProgress < Notify.Progress);
	}

	void StopAudio(UAudioComponent* Audio, const float FadeOutTime)
	{
		if (!Audio) return;
		if (FadeOutTime > 0.0f)
		{
			Audio->FadeOut(FadeOutTime, 0.0f);
		}
		else
		{
			Audio->Stop();
		}
	}
}

void ATerKeyframeGate::StartMoving(const bool bOpen, const bool bImmediate)
{
	const float Target = bOpen ? 1.0f : 0.0f;
	if (bOpenRequested == bOpen && (TimeAlpha == Target || IsActorTickEnabled()) && !bImmediate)
	{
		return;
	}
	bOpenRequested = bOpen;
	const uint32 Revision = ++MoveRevision;
	StopMovementEffects();
	if (bImmediate)
	{
		TimeAlpha = Target;
		PoseProgress = Target;
		ApplyPose(Target);
		if (Revision != MoveRevision) return;
		SetActorTickEnabled(false);
		SetBeacons(false);
		OnGateMoveFinished.Broadcast(bOpen);
		return;
	}
	if (TimeAlpha == Target)
	{
		return;
	}
	NotifyProgress = PoseProgress;
	SetActorTickEnabled(true);
	SetBeacons(true);
	OnGateMoveStarted.Broadcast(bOpen);
	const float Start = bOpen ? 0.0f : 1.0f;
	if (Revision == MoveRevision && PoseProgress == Start)
	{
		DispatchMovementNotifies(Start, Start, bOpen, Revision, true);
	}
	else if (Revision == MoveRevision)
	{
		// Reversed mid-way: the start markers were never crossed, so restart the loop already active at this pose.
		ResumeMovementLoop(bOpen);
	}
}

void ATerKeyframeGate::ResumeMovementLoop(const bool bOpening)
{
	const FTerKeyframeGateNotify* Loop = nullptr;
	for (const FTerKeyframeGateNotify& Notify : GetNotifies(bOpening))
	{
		if (!Notify.bLoopUntilMovementEnds)
		{
			continue;
		}
		const bool bPassed = bOpening ? Notify.Progress <= PoseProgress : Notify.Progress >= PoseProgress;
		if (!bPassed)
		{
			continue;
		}
		if (HasEndAhead(Notify, bOpening))
		{
			// Ranged loops overlap freely: resume each one whose range still covers this pose.
			if (bOpening ? PoseProgress < Notify.EndProgress : PoseProgress > Notify.EndProgress)
			{
				PlayNotify(Notify, bOpening);
			}
			continue;
		}
		if (!Loop || (bOpening ? Notify.Progress > Loop->Progress : Notify.Progress < Loop->Progress))
		{
			Loop = &Notify;
		}
	}
	if (Loop)
	{
		PlayNotify(*Loop, bOpening);
	}
}

void ATerKeyframeGate::StopEndedEffects(const bool bOpening)
{
	EndingEffects.RemoveAllSwap([this, bOpening](const FEndingEffect& Ending)
	{
		UAudioComponent* Audio = Ending.Audio.Get();
		UNiagaraComponent* Niagara = Ending.Niagara.Get();
		if (!Audio && !Niagara)
		{
			return true;
		}
		if (bOpening ? NotifyProgress < Ending.EndProgress : NotifyProgress > Ending.EndProgress)
		{
			return false;
		}
		StopAudio(Audio, Ending.FadeOutTime);
		if (Niagara)
		{
			Niagara->Deactivate();
		}
		return true;
	});
}

void ATerKeyframeGate::DispatchMovementNotifies(const float Previous, const float Current, const bool bOpening,
	const uint32 Revision, const bool bAtStart)
{
	const float Target = bOpening ? 1.0f : 0.0f;
	const TArray<FTerKeyframeGateNotify>& Notifies = GetNotifies(bOpening);
	for (int32 Index = 0; Index < Notifies.Num() && Revision == MoveRevision; ++Index)
	{
		const FTerKeyframeGateNotify& Notify = Notifies[Index];
		const float Marker = Notify.Progress;
		// Arrival cues wait until movement actually completes.
		const bool bInRange = bOpening ? Previous < Marker && Marker <= Current : Current <= Marker && Marker < Previous;
		const bool bCrossed = bAtStart ? Marker == Current : (Marker == Target ? TimeAlpha == Target : bInRange);
		if (bCrossed)
		{
			PlayNotify(Notify, bOpening);
			OnGateNotify.Broadcast(Notify.Name, bOpening);
		}
	}
}

USceneComponent* ATerKeyframeGate::FindNotifyComponent(const FName ComponentName) const
{
	if (!ComponentName.IsNone())
	{
		TInlineComponentArray<USceneComponent*> Components(this);
		if (USceneComponent* const* Found = Components.FindByPredicate([ComponentName](const USceneComponent* Component)
		{
			return IsValid(Component) && Component->GetFName() == ComponentName;
		}))
		{
			return *Found;
		}
	}
	return GetRootComponent();
}

void ATerKeyframeGate::PlayNotify(const FTerKeyframeGateNotify& Notify, const bool bOpening)
{
	const bool bEnds = HasEndAhead(Notify, bOpening);
	PlayNotifySound(Notify, bEnds);
	SpawnNotifyNiagara(Notify, bEnds);
}

void ATerKeyframeGate::SpawnNotifyNiagara(const FTerKeyframeGateNotify& Notify, const bool bEnds)
{
	if (!Notify.NiagaraSystem) return;
	UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAttached(Notify.NiagaraSystem,
		FindNotifyComponent(Notify.NiagaraComponent), NAME_None, Notify.NiagaraOffset, Notify.NiagaraRotation,
		EAttachLocation::KeepRelativeOffset, true);
	if (!Effect) return;
	if (bEnds)
	{
		EndingEffects.Add({nullptr, Effect, Notify.EndProgress, 0.0f});
	}
	else if (Notify.bLoopUntilMovementEnds)
	{
		MovementEffects.Add(Effect);
	}
}

void ATerKeyframeGate::PlayNotifySound(const FTerKeyframeGateNotify& Notify, const bool bEnds)
{
	if (!Notify.SoundTag.IsValid()) return;
	UTerSoundSubsystem* Sounds = UTerSoundSubsystem::Get(this);
	if (!Sounds) return;

	USceneComponent* Emitter = FindNotifyComponent(Notify.SoundComponent);
	UAudioComponent* Audio = nullptr;
	if (Notify.bLoopUntilMovementEnds && !bEnds)
	{
		// One open-ended loop at a time: a later loop marker takes over from the previous one.
		StopAudio(MovementSound.Get(), 0.0f);
		MovementSound = Sounds->SpawnAttachedFadeIn(Notify.SoundTag, Emitter, 0.12f);
	}
	else if (Notify.bLoopUntilMovementEnds)
	{
		Audio = Sounds->SpawnAttachedFadeIn(Notify.SoundTag, Emitter, 0.12f);
	}
	else if (bEnds)
	{
		Audio = Sounds->SpawnAttached(Notify.SoundTag, Emitter);
	}
	else
	{
		Sounds->PlayAtLocation(Notify.SoundTag, Emitter->GetComponentLocation(), this);
	}
	if (Audio)
	{
		EndingEffects.Add({Audio, nullptr, Notify.EndProgress, Notify.EndFadeOutTime});
	}
}

void ATerKeyframeGate::StopMovementEffects(const float FadeOutTime)
{
	StopAudio(MovementSound.Get(), FadeOutTime);
	MovementSound.Reset();
	for (const TWeakObjectPtr<UNiagaraComponent>& Effect : MovementEffects)
	{
		if (UNiagaraComponent* Niagara = Effect.Get())
		{
			Niagara->Deactivate();
		}
	}
	MovementEffects.Reset();
	for (const FEndingEffect& Ending : EndingEffects)
	{
		StopAudio(Ending.Audio.Get(), FadeOutTime);
		if (UNiagaraComponent* Niagara = Ending.Niagara.Get())
		{
			Niagara->Deactivate();
		}
	}
	EndingEffects.Reset();
}

void ATerKeyframeGate::SetBeacons(const bool bOn)
{
	for (const TWeakObjectPtr<USceneComponent>& Rotor : BeaconRotorComponents)
	{
		if (USceneComponent* Component = Rotor.Get())
		{
			Component->SetVisibility(bOn, true);
		}
	}
	for (const TWeakObjectPtr<UPrimitiveComponent>& Lens : BeaconLensComponents)
	{
		if (UPrimitiveComponent* Component = Lens.Get())
		{
			Component->SetCustomPrimitiveDataFloat(0, bOn ? 1.0f : 0.0f);
			Component->SetCustomPrimitiveDataFloat(1, BeaconSpinSpeed);
		}
	}
}

void ATerKeyframeGate::OpenGate()
{
	StartMoving(true, false);
}

void ATerKeyframeGate::CloseGate()
{
	StartMoving(false, false);
}

void ATerKeyframeGate::SetEventActive_Implementation(const bool bActive, const bool bImmediate)
{
	StartMoving(bActive, bImmediate);
}

bool ATerKeyframeGate::IsEventActive_Implementation() const
{
	return bOpenRequested;
}

void ATerKeyframeGate::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsActorTickEnabled()) return;
	const uint32 Revision = MoveRevision;
	const bool bOpening = bOpenRequested;
	const float Target = bOpening ? 1.0f : 0.0f;
	const float PreviousTimeAlpha = TimeAlpha;
	TimeAlpha = FMath::FInterpConstantTo(TimeAlpha, Target, DeltaSeconds, 1.0f / FMath::Max(0.05f, OpenDuration));
	const bool bFinished = TimeAlpha == Target;
	// Stages and notifies share the time axis; easing happens per stage inside ApplyPose.
	PoseProgress = TimeAlpha;
	ApplyPose(PoseProgress);
	if (Revision != MoveRevision) return;
	for (const TWeakObjectPtr<USceneComponent>& Rotor : BeaconRotorComponents)
	{
		if (USceneComponent* Component = Rotor.Get())
		{
			Component->AddLocalRotation(FRotator(0.0f, BeaconSpinSpeed * DeltaSeconds, 0.0f));
		}
	}
	const float Previous = NotifyProgress;
	NotifyProgress = bOpening ? FMath::Max(Previous, PoseProgress) : FMath::Min(Previous, PoseProgress);
	if (PreviousTimeAlpha != TimeAlpha && (Previous != NotifyProgress || bFinished))
	{
		DispatchMovementNotifies(Previous, NotifyProgress, bOpening, Revision);
	}
	if (Revision == MoveRevision && !EndingEffects.IsEmpty())
	{
		StopEndedEffects(bOpening);
	}
	if (bFinished && Revision == MoveRevision)
	{
		StopMovementEffects(0.12f);
		SetActorTickEnabled(false);
		SetBeacons(false);
		OnGateMoveFinished.Broadcast(bOpening);
	}
}
