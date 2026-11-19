#include "Combat/TerTimeControlSubsystem.h"

#include "Combat/TerTimeControlSettings.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "NiagaraComponent.h"
#include "Sound/TerSoundSubsystem.h"

FTerTimeSample TerTime::GetSample(const UWorld& World)
{
	return {World.GetTimeSeconds(), World.GetRealTimeSeconds()};
}

float TerTime::GetDeltaSeconds(float WorldDeltaSeconds, float RealDeltaSeconds,
	ETerTimeBasis Basis, float PlayerTimeDilation)
{
	switch (Basis)
	{
	case ETerTimeBasis::World: return WorldDeltaSeconds;
	case ETerTimeBasis::Player: return WorldDeltaSeconds * PlayerTimeDilation;
	case ETerTimeBasis::Real: return RealDeltaSeconds;
	}
	return 0.0f;
}

void FTerTimeClock::Reset(const FTerTimeSample& Sample)
{
	Previous = Sample;
	bInitialized = true;
}

float FTerTimeClock::Advance(const FTerTimeSample& Sample, ETerTimeBasis Basis, float PlayerTimeDilation)
{
	const float DeltaSeconds = bInitialized
		? TerTime::GetDeltaSeconds(static_cast<float>(Sample.WorldSeconds - Previous.WorldSeconds),
			static_cast<float>(Sample.RealSeconds - Previous.RealSeconds), Basis, PlayerTimeDilation)
		: 0.0f;
	Reset(Sample);
	return DeltaSeconds;
}

bool UTerTimeControlSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld();
}

void UTerTimeControlSubsystem::Deinitialize()
{
	Timers.Reset();
	EffectTimers.Reset();
	TimePlayer.Reset();
	PlayerClock = FTerTimeClock();
	PlayerTimeSeconds = 0.0;
	LastPlayerClockWorldTime = -1.0;
	for (const auto& Entry : HitStopStates)
	{
		RestoreHitStop(Entry.Value);
	}
	HitStopStates.Reset();
	CinematicHitStopSuppressedActors.Reset();
	for (const auto& Entry : OriginalActorTimeDilations)
	{
		if (AActor* Actor = Entry.Key.Get())
		{
			Actor->CustomTimeDilation = Entry.Value;
		}
	}
	OriginalActorTimeDilations.Reset();
	for (const FActorEffectState& State : ActorEffects)
	{
		if (UNiagaraComponent* Effect = State.Effect.Get())
		{
			Effect->SetCustomTimeDilation(State.OriginalDilation);
			Effect->SetForceSolo(State.bOriginalForceSolo);
		}
	}
	ActorEffects.Reset();
	if (!SlowMotionRequests.IsEmpty())
	{
		GetWorld()->GetWorldSettings()->SetTimeDilation(OriginalTimeDilation);
		if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this)) { Sound->UpdateBossSoundTimeDilation(GetWorld()); }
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
	else
	{
		UpdatePlayerClock();
	}
	UpdateHitStops();
	UpdateTimers();
}

bool UTerTimeControlSubsystem::IsTickable() const
{
	return Super::IsTickable() && (!SlowMotionRequests.IsEmpty() || !HitStopStates.IsEmpty() || TimePlayer.IsValid()
		|| !Timers.IsEmpty());
}

FGuid UTerTimeControlSubsystem::SetTimer(ETerTimeBasis Basis, float Seconds, FSimpleDelegate Callback)
{
	if (!FMath::IsFinite(Seconds) || !Callback.IsBound()) return FGuid();
	const FGuid Handle = FGuid::NewGuid();
	Timers.Add(Handle, {Basis, GetTimeSeconds(Basis) + FMath::Max(0.0f, Seconds), MoveTemp(Callback)});
	return Handle;
}

bool UTerTimeControlSubsystem::RestartTimer(const FGuid& Handle, float Seconds)
{
	FTimerState* Timer = Timers.Find(Handle);
	if (!Timer || !FMath::IsFinite(Seconds)) return false;
	Timer->EndTime = GetTimeSeconds(Timer->Basis) + FMath::Max(0.0f, Seconds);
	return true;
}

void UTerTimeControlSubsystem::ClearTimer(const FGuid& Handle)
{
	Timers.Remove(Handle);
}

float UTerTimeControlSubsystem::GetTimerRemaining(const FGuid& Handle)
{
	const FTimerState* Timer = Timers.Find(Handle);
	return Timer ? static_cast<float>(FMath::Max(0.0, Timer->EndTime - GetTimeSeconds(Timer->Basis))) : -1.0f;
}

FGuid UTerTimeControlSubsystem::SetEffectTimer(UAbilitySystemComponent& AbilitySystem,
	FActiveGameplayEffectHandle Effect, ETerTimeBasis Basis, float Seconds)
{
	if (const FGuid* Existing = EffectTimers.Find(Effect)) ClearTimer(*Existing);
	const FGuid Timer = SetTimer(Basis, Seconds, FSimpleDelegate::CreateWeakLambda(this,
		[this, WeakAbilitySystem = TWeakObjectPtr<UAbilitySystemComponent>(&AbilitySystem), Effect]()
		{
			EffectTimers.Remove(Effect);
			if (UAbilitySystemComponent* Owner = WeakAbilitySystem.Get()) Owner->RemoveActiveGameplayEffect(Effect);
		}));
	if (Timer.IsValid()) EffectTimers.Add(Effect, Timer);
	return Timer;
}

void UTerTimeControlSubsystem::HandleTimedEffectRemoved(const FGameplayEffectRemovalInfo&, FActiveGameplayEffectHandle Handle)
{
	if (const FGuid* Existing = EffectTimers.Find(Handle))
	{
		ClearTimer(*Existing);
		EffectTimers.Remove(Handle);
	}
}

void UTerTimeControlSubsystem::StartEffectTimer(UAbilitySystemComponent& AbilitySystem,
	FActiveGameplayEffect& ActiveEffect, ETerTimeBasis Basis, float Seconds)
{
	// Called while the effect is being added, before a handle lookup is reliable.
	if (SetEffectTimer(AbilitySystem, ActiveEffect.Handle, Basis, Seconds).IsValid())
		ActiveEffect.EventSet.OnEffectRemoved.AddUObject(this, &ThisClass::HandleTimedEffectRemoved, ActiveEffect.Handle);
}

bool UTerTimeControlSubsystem::StartEffectTimer(UAbilitySystemComponent& AbilitySystem,
	FActiveGameplayEffectHandle Handle, ETerTimeBasis Basis, float Seconds)
{
	FOnActiveGameplayEffectRemoved_Info* Removed = AbilitySystem.OnGameplayEffectRemoved_InfoDelegate(Handle);
	if (!Removed || !SetEffectTimer(AbilitySystem, Handle, Basis, Seconds).IsValid()) return false;
	Removed->AddUObject(this, &ThisClass::HandleTimedEffectRemoved, Handle);
	return true;
}

bool UTerTimeControlSubsystem::RestartEffectTimer(FActiveGameplayEffectHandle Handle, float Seconds)
{
	const FGuid* Timer = EffectTimers.Find(Handle);
	return Timer && RestartTimer(*Timer, Seconds);
}

float UTerTimeControlSubsystem::GetEffectTimeRemaining(FActiveGameplayEffectHandle Handle)
{
	const FGuid* Timer = EffectTimers.Find(Handle);
	return Timer ? GetTimerRemaining(*Timer) : -1.0f;
}

void UTerTimeControlSubsystem::UpdateTimers()
{
	if (Timers.IsEmpty()) return;
	const double Now[] = {GetTimeSeconds(ETerTimeBasis::World), GetTimeSeconds(ETerTimeBasis::Player),
		GetTimeSeconds(ETerTimeBasis::Real)};
	static_assert(static_cast<int32>(ETerTimeBasis::World) == 0 && static_cast<int32>(ETerTimeBasis::Player) == 1
		&& static_cast<int32>(ETerTimeBasis::Real) == 2);
	TArray<FSimpleDelegate, TInlineAllocator<4>> Expired;
	for (auto It = Timers.CreateIterator(); It; ++It)
	{
		if (Now[static_cast<int32>(It->Value.Basis)] < It->Value.EndTime) continue;
		Expired.Add(MoveTemp(It->Value.Callback));
		It.RemoveCurrent();
	}
	// Removed before running: callbacks may set, restart or clear other timers.
	for (const FSimpleDelegate& Callback : Expired) Callback.ExecuteIfBound();
}

TStatId UTerTimeControlSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTerTimeControlSubsystem, STATGROUP_Tickables);
}

void UTerTimeControlSubsystem::SetTimePlayer(AActor* Player)
{
	if (Player && (!IsValid(Player) || Player->GetWorld() != GetWorld())) return;
	if (TimePlayer.Get() == Player) return;
	UpdatePlayerClock();
	TimePlayer = Player;
	const FTerTimeSample Sample = TerTime::GetSample(*GetWorld());
	PlayerClock.Reset(Sample);
	LastPlayerClockWorldTime = Sample.WorldSeconds;
}

double UTerTimeControlSubsystem::GetTimeSeconds(ETerTimeBasis Basis)
{
	if (Basis == ETerTimeBasis::World) return GetWorld()->GetTimeSeconds();
	if (Basis == ETerTimeBasis::Real) return GetWorld()->GetRealTimeSeconds();
	UpdatePlayerClock();
	return PlayerTimeSeconds;
}

float UTerTimeControlSubsystem::GetDeltaSeconds(ETerTimeBasis Basis) const
{
	const AActor* Player = TimePlayer.Get();
	return TerTime::GetDeltaSeconds(GetWorld()->GetDeltaSeconds(),
		GetWorld()->GetTime().GetDeltaRealTimeSeconds(), Basis, Player ? Player->CustomTimeDilation : 0.0f);
}

void UTerTimeControlSubsystem::UpdatePlayerClock()
{
	const AActor* Player = TimePlayer.Get();
	if (!Player) return;
	const double WorldTime = GetWorld()->GetTimeSeconds();
	if (WorldTime == LastPlayerClockWorldTime) return;
	LastPlayerClockWorldTime = WorldTime;
	PlayerTimeSeconds += PlayerClock.Advance(TerTime::GetSample(*GetWorld()),
		ETerTimeBasis::Player, Player->CustomTimeDilation);
}

FGuid UTerTimeControlSubsystem::RequestSlowMotion(const FRichCurve& Curve, const float Duration, const int32 Priority,
	AActor* FullSpeedActor, const float FullSpeedDelay)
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
	Request.FullSpeedActor = FullSpeedActor;
	Request.FullSpeedDelay = FMath::Max(0.0f, FullSpeedDelay);
	UpdateSlowMotion();
	return Handle;
}

FGuid UTerTimeControlSubsystem::RequestAnimationSlowMotion(const FRichCurve& Curve,
	USkeletalMeshComponent* Mesh, const int32 Priority)
{
	if (!IsValid(Mesh) || !IsValid(Mesh->GetOwner()) || Mesh->GetWorld() != GetWorld() || Curve.GetNumKeys() == 0)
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
	Request.Priority = Priority;
	Request.FullSpeedActor = Mesh->GetOwner();
	Request.StartTime = GetWorld()->GetRealTimeSeconds();
	Request.bAnimationDriven = true;
	Request.AnimationMesh = Mesh;
	UpdateSlowMotion();
	return Handle;
}

void UTerTimeControlSubsystem::UpdateSlowMotionProgress(const FGuid& Handle, const float Progress)
{
	if (FSlowMotionRequest* Request = SlowMotionRequests.Find(Handle);
		Request && Request->bAnimationDriven && FMath::IsFinite(Progress))
	{
		Request->AnimationProgress = FMath::Clamp(Progress, 0.0f, 1.0f);
	}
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
	// Account for elapsed time before changing the world's or a player's dilation.
	UpdatePlayerClock();
	const double Now = GetWorld()->GetRealTimeSeconds();
	bool bHasSelectedRequest = false;
	int32 SelectedPriority = 0;
	float SelectedMultiplier = 1.0f;
	TSet<AActor*> FullSpeedActors;
	for (auto It = SlowMotionRequests.CreateIterator(); It; ++It)
	{
		const FSlowMotionRequest& Request = It.Value();
		const double Elapsed = Now - Request.StartTime;
		const USkeletalMeshComponent* Mesh = Request.AnimationMesh.Get();
		if (Request.bAnimationDriven ? (!Mesh || !Mesh->IsRegistered() || !Request.FullSpeedActor.IsValid())
			: Elapsed >= Request.Duration)
		{
			It.RemoveCurrent();
			continue;
		}
		if (AActor* Actor = Request.FullSpeedActor.Get(); Actor && Elapsed >= Request.FullSpeedDelay)
		{
			FullSpeedActors.Add(Actor);
		}

		const float Progress = Request.bAnimationDriven ? Request.AnimationProgress
			: FMath::Clamp(static_cast<float>(Elapsed / Request.Duration), 0.0f, 1.0f);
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
	const float AppliedDilation = GetWorld()->GetWorldSettings()->SetTimeDilation(OriginalTimeDilation * SelectedMultiplier);
	for (auto It = OriginalActorTimeDilations.CreateIterator(); It; ++It)
	{
		AActor* Actor = It.Key().Get();
		if (!Actor || !FullSpeedActors.Contains(Actor))
		{
			if (Actor)
			{
				Actor->CustomTimeDilation = It.Value();
			}
			It.RemoveCurrent();
		}
	}
	for (AActor* Actor : FullSpeedActors)
	{
		const TWeakObjectPtr<AActor> Key(Actor);
		if (!OriginalActorTimeDilations.Contains(Key))
		{
			OriginalActorTimeDilations.Add(Key, Actor->CustomTimeDilation);
		}
		Actor->CustomTimeDilation = OriginalActorTimeDilations[Key] * OriginalTimeDilation /
			FMath::Max(AppliedDilation, UE_SMALL_NUMBER);
	}
	UpdateActorEffects();
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this)) { Sound->UpdateBossSoundTimeDilation(GetWorld()); }
}

void UTerTimeControlSubsystem::RegisterActorEffect(UNiagaraComponent* Effect, AActor* SourceActor)
{
	if (!IsValid(Effect) || !IsValid(SourceActor) || Effect->GetWorld() != GetWorld()
		|| SourceActor->GetWorld() != GetWorld())
	{
		return;
	}
	// Prune completed effects even when no slow-motion request is ticking the subsystem.
	UpdateActorEffects();
	FActorEffectState& State = ActorEffects.AddDefaulted_GetRef();
	State.Effect = Effect;
	State.SourceActor = SourceActor;
	State.OriginalDilation = Effect->GetCustomTimeDilation();
	State.bOriginalForceSolo = Effect->GetForceSolo();
	ApplyActorEffectDilation(State);
}

void UTerTimeControlSubsystem::ApplyActorEffectDilation(const FActorEffectState& State) const
{
	UNiagaraComponent* Effect = State.Effect.Get();
	const bool bFullSpeed = OriginalActorTimeDilations.Contains(State.SourceActor);
	float Dilation = State.OriginalDilation;
	if (bFullSpeed)
	{
		// Solo Niagara ticks already receive their owning actor's CustomTimeDilation.
		// Keep solo mode explicit: a resulting dilation of 1 must not switch back to world-time batching.
		const AActor* EffectOwner = Effect->GetOwner();
		const float OwnerDilation = EffectOwner ? EffectOwner->CustomTimeDilation : 1.0f;
		Dilation *= OriginalTimeDilation /
			FMath::Max(GetWorld()->GetWorldSettings()->TimeDilation * OwnerDilation, UE_SMALL_NUMBER);
	}
	Effect->SetForceSolo(bFullSpeed || State.bOriginalForceSolo);
	Effect->SetCustomTimeDilation(Dilation);
}

void UTerTimeControlSubsystem::UpdateActorEffects()
{
	for (int32 Index = ActorEffects.Num() - 1; Index >= 0; --Index)
	{
		const FActorEffectState& State = ActorEffects[Index];
		UNiagaraComponent* Effect = State.Effect.Get();
		if (!Effect || !Effect->IsActive() || !State.SourceActor.IsValid())
		{
			if (Effect)
			{
				Effect->SetCustomTimeDilation(State.OriginalDilation);
				Effect->SetForceSolo(State.bOriginalForceSolo);
			}
			ActorEffects.RemoveAtSwap(Index, 1, EAllowShrinking::No);
			continue;
		}
		ApplyActorEffectDilation(State);
	}
}

void UTerTimeControlSubsystem::RequestHitStop(AActor* Attacker, AActor* Victim, const float Duration, const float PoiseDamage)
{
	if (!FMath::IsFinite(Duration) || Duration <= 0.0f)
	{
		return;
	}
	const UTerTimeControlSettings* Settings = GetDefault<UTerTimeControlSettings>();
	const float MaxPoiseDamage = FMath::Max(Settings->MaxPoiseDamage, 0.01f);
	const float PoiseRatio = FMath::IsFinite(PoiseDamage) ? FMath::Clamp(PoiseDamage / MaxPoiseDamage, 0.0f, 1.0f) : 0.0f;
	const float MinMultiplier = FMath::Max(Settings->MinHitStopMultiplier, 0.0f);
	const float MaxMultiplier = FMath::Max(Settings->MaxHitStopMultiplier, MinMultiplier);
	const float ScaledDuration = Duration * FMath::Lerp(MinMultiplier, MaxMultiplier, PoiseRatio);
	if (!FMath::IsFinite(ScaledDuration) || ScaledDuration <= 0.0f)
	{
		return;
	}
	const double EndTime = GetWorld()->GetRealTimeSeconds() + ScaledDuration;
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
	if (CinematicHitStopSuppressedActors.Contains(Character))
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

void UTerTimeControlSubsystem::SetCinematicHitStopSuppressed(AActor* Actor, bool bSuppressed)
{
	for (auto It = CinematicHitStopSuppressedActors.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
	if (!IsValid(Actor) || Actor->GetWorld() != GetWorld())
	{
		return;
	}

	if (bSuppressed)
	{
		CinematicHitStopSuppressedActors.Add(Actor);
		CancelHitStop(Actor);
	}
	else
	{
		CinematicHitStopSuppressedActors.Remove(Actor);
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
