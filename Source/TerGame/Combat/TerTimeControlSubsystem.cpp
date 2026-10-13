#include "Combat/TerTimeControlSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"

bool UTerTimeControlSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld();
}

void UTerTimeControlSubsystem::Deinitialize()
{
	for (const auto& Entry : HitStopStates)
	{
		RestoreHitStop(Entry.Value);
	}
	HitStopStates.Reset();
	if (!SlowMotionRequests.IsEmpty())
	{
		GetWorld()->GetWorldSettings()->SetTimeDilation(OriginalTimeDilation);
		SlowMotionRequests.Reset();
	}
	Super::Deinitialize();
}

void UTerTimeControlSubsystem::Tick(float DeltaTime)
{
	if (!SlowMotionRequests.IsEmpty())
	{
		UpdateSlowMotion();
	}
	UpdateHitStops();
}

bool UTerTimeControlSubsystem::IsTickable() const
{
	return Super::IsTickable() && (!SlowMotionRequests.IsEmpty() || !HitStopStates.IsEmpty());
}

TStatId UTerTimeControlSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTerTimeControlSubsystem, STATGROUP_Tickables);
}

FGuid UTerTimeControlSubsystem::RequestSlowMotion(const FRichCurve& Curve, const float Duration, const int32 Priority)
{
	if (!FMath::IsFinite(Duration) || Duration <= 0.0f || Curve.GetNumKeys() == 0)
	{
		return FGuid();
	}
	if (SlowMotionRequests.IsEmpty())
	{
		OriginalTimeDilation = GetWorld()->GetWorldSettings()->TimeDilation;
	}

	const FGuid Handle = FGuid::NewGuid();
	FSlowMotionRequest& Request = SlowMotionRequests.Add(Handle);
	Request.Curve = Curve;
	Request.StartTime = GetWorld()->GetRealTimeSeconds();
	Request.Duration = Duration;
	Request.Priority = Priority;
	UpdateSlowMotion();
	return Handle;
}

void UTerTimeControlSubsystem::CancelSlowMotion(const FGuid& Handle)
{
	if (SlowMotionRequests.Remove(Handle) > 0)
	{
		UpdateSlowMotion();
	}
}

void UTerTimeControlSubsystem::UpdateSlowMotion()
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	bool bHasSelectedRequest = false;
	int32 SelectedPriority = 0;
	float SelectedMultiplier = 1.0f;
	for (auto It = SlowMotionRequests.CreateIterator(); It; ++It)
	{
		const FSlowMotionRequest& Request = It.Value();
		const double Elapsed = Now - Request.StartTime;
		if (Elapsed >= Request.Duration)
		{
			It.RemoveCurrent();
			continue;
		}

		const float Progress = FMath::Clamp(static_cast<float>(Elapsed / Request.Duration), 0.0f, 1.0f);
		const float CurveValue = Request.Curve.Eval(Progress);
		const float Multiplier = FMath::IsFinite(CurveValue) ? FMath::Clamp(CurveValue, 0.01f, 1.0f) : 1.0f;
		if (!bHasSelectedRequest || Request.Priority > SelectedPriority
			|| (Request.Priority == SelectedPriority && Multiplier < SelectedMultiplier))
		{
			bHasSelectedRequest = true;
			SelectedPriority = Request.Priority;
			SelectedMultiplier = Multiplier;
		}
	}
	GetWorld()->GetWorldSettings()->SetTimeDilation(OriginalTimeDilation * SelectedMultiplier);
}

void UTerTimeControlSubsystem::RequestHitStop(AActor* Attacker, AActor* Victim, const float Duration)
{
	if (!FMath::IsFinite(Duration) || Duration <= 0.0f)
	{
		return;
	}
	const double EndTime = GetWorld()->GetRealTimeSeconds() + Duration;
	ApplyHitStop(Cast<ACharacter>(Attacker), EndTime);
	if (Victim != Attacker)
	{
		ApplyHitStop(Cast<ACharacter>(Victim), EndTime);
	}
}

void UTerTimeControlSubsystem::ApplyHitStop(ACharacter* Character, const double EndTime)
{
	if (!IsValid(Character) || Character->GetWorld() != GetWorld())
	{
		return;
	}
	if (FHitStopState* Existing = HitStopStates.Find(Character))
	{
		Existing->EndTime = FMath::Max(Existing->EndTime, EndTime);
		return;
	}

	USkeletalMeshComponent* Mesh = Character->GetMesh();
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	if (!Mesh || !Movement || Mesh->IsSimulatingPhysics())
	{
		return;
	}

	FHitStopState& State = HitStopStates.Add(Character);
	State.Mesh = Mesh;
	State.Movement = Movement;
	State.EndTime = EndTime;
	State.bWasAnimationPaused = Mesh->bPauseAnims;
	State.bWasMovementTickEnabled = Movement->IsComponentTickEnabled();
	Mesh->bPauseAnims = true;
	Movement->SetComponentTickEnabled(false);
}

void UTerTimeControlSubsystem::CancelHitStop(AActor* Actor)
{
	ACharacter* Character = Cast<ACharacter>(Actor);
	if (FHitStopState* State = HitStopStates.Find(Character))
	{
		RestoreHitStop(*State);
		HitStopStates.Remove(Character);
	}
}

void UTerTimeControlSubsystem::UpdateHitStops()
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	for (auto It = HitStopStates.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || Now >= It.Value().EndTime)
		{
			RestoreHitStop(It.Value());
			It.RemoveCurrent();
		}
	}
}

void UTerTimeControlSubsystem::RestoreHitStop(const FHitStopState& State)
{
	if (USkeletalMeshComponent* Mesh = State.Mesh.Get())
	{
		Mesh->bPauseAnims = State.bWasAnimationPaused;
	}
	if (UCharacterMovementComponent* Movement = State.Movement.Get())
	{
		Movement->SetComponentTickEnabled(State.bWasMovementTickEnabled);
	}
}
