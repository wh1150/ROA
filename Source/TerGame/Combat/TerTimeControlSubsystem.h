#pragma once

#include "Combat/TerTimeTypes.h"
#include "ActiveGameplayEffectHandle.h"
#include "Curves/RichCurve.h"
#include "Misc/Guid.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerTimeControlSubsystem.generated.h"

class AActor;
class ACharacter;
class UAbilitySystemComponent;
struct FActiveGameplayEffect;
struct FGameplayEffectRemovalInfo;
class USkeletalMeshComponent;
class UCharacterMovementComponent;
class UNiagaraComponent;
class UWorld;

struct FTerTimeSample
{
	double WorldSeconds = 0.0;
	double RealSeconds = 0.0;
};

namespace TerTime
{
	TERGAME_API FTerTimeSample GetSample(const UWorld& World);

	/** WorldDeltaSeconds must not already include the player's CustomTimeDilation. */
	TERGAME_API float GetDeltaSeconds(float WorldDeltaSeconds, float RealDeltaSeconds,
		ETerTimeBasis Basis, float PlayerTimeDilation);
}

/** Caller-owned clock for contexts without a game-world subsystem, including editor previews. */
struct TERGAME_API FTerTimeClock
{
	void Reset(const FTerTimeSample& Sample);
	/** First advance without Reset establishes the baseline and returns zero. */
	float Advance(const FTerTimeSample& Sample, ETerTimeBasis Basis, float PlayerTimeDilation);

private:
	FTerTimeSample Previous;
	bool bInitialized = false;
};

UCLASS()
class TERGAME_API UTerTimeControlSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override;
	virtual TStatId GetStatId() const override;

	/** Single-player clock source, updated by the player controller on possession changes. */
	UFUNCTION(BlueprintCallable, Category="Ter|Time")
	void SetTimePlayer(AActor* Player);

	/** Player time accumulates world time scaled by the designated player's CustomTimeDilation.
	 * It remains continuous across possession changes and ignores animation/movement hit stop.
	 * Without a player it retains its last value. Clocks are world-local and not replicated. */
	UFUNCTION(BlueprintPure, Category="Ter|Time")
	double GetTimeSeconds(ETerTimeBasis Basis);

	UFUNCTION(BlueprintPure, Category="Ter|Time")
	float GetDeltaSeconds(ETerTimeBasis Basis) const;

	/** Curve X is normalized real-time progress; Y multiplies the original world dilation.
	 * FullSpeedActor cancels the world slow motion on its ticks after FullSpeedDelay real-time seconds. */
	FGuid RequestSlowMotion(const FRichCurve& Curve, float Duration, int32 Priority = 0,
		AActor* FullSpeedActor = nullptr, float FullSpeedDelay = 0.0f);
	/** Animation-driven requests keep the mesh owner at full speed and remain until cancelled. */
	FGuid RequestAnimationSlowMotion(const FRichCurve& Curve, USkeletalMeshComponent* Mesh, int32 Priority = 0);
	void UpdateSlowMotionProgress(const FGuid& Handle, float Progress);
	void CancelSlowMotion(const FGuid& Handle);

	/** Keeps an attack effect on its source actor's slow-motion clock, including detached effects. */
	void RegisterActorEffect(UNiagaraComponent* Effect, AActor* SourceActor);

	/** Scales base duration by applied poise damage and global settings. Overlaps extend each character's real-time deadline. */
	void RequestHitStop(AActor* Attacker, AActor* Victim, float Duration, float PoiseDamage);
	void CancelHitStop(AActor* Actor);
	/** Single cinematic owner per pawn. Suppression cancels existing hit stop without replaying it on release. */
	void SetCinematicHitStopSuppressed(AActor* Actor, bool bSuppressed);

	/** One-shot callback once the Basis clock passes now + Seconds. Checked on this subsystem's tick, so
	 * World/Player timers stop while paused and Real timers fire after resume. */
	FGuid SetTimer(ETerTimeBasis Basis, float Seconds, FSimpleDelegate Callback);
	/** Restarts from now on the timer's own basis. False when the timer already fired or was cleared. */
	bool RestartTimer(const FGuid& Handle, float Seconds);
	void ClearTimer(const FGuid& Handle);
	/** Negative when the timer does not exist. */
	float GetTimerRemaining(const FGuid& Handle);

	/** Authority-only expiry for an active GE that GAS keeps infinite. Early removal clears the timer. */
	void StartEffectTimer(UAbilitySystemComponent& AbilitySystem, FActiveGameplayEffect& ActiveEffect,
		ETerTimeBasis Basis, float Seconds);
	/** Same, for an effect that is already active on AbilitySystem. False when the handle is not active. */
	bool StartEffectTimer(UAbilitySystemComponent& AbilitySystem, FActiveGameplayEffectHandle Handle,
		ETerTimeBasis Basis, float Seconds);
	bool RestartEffectTimer(FActiveGameplayEffectHandle Handle, float Seconds);
	/** Negative when the effect has no Ter timer. */
	float GetEffectTimeRemaining(FActiveGameplayEffectHandle Handle);

private:
	struct FTimerState
	{
		ETerTimeBasis Basis = ETerTimeBasis::World;
		double EndTime = 0.0;
		FSimpleDelegate Callback;
	};

	struct FActorEffectState
	{
		TWeakObjectPtr<UNiagaraComponent> Effect;
		TWeakObjectPtr<AActor> SourceActor;
		float OriginalDilation = 1.0f;
		bool bOriginalForceSolo = false;
	};

	struct FHitStopState
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		TWeakObjectPtr<UCharacterMovementComponent> Movement;
		double EndTime = 0.0;
		bool bWasAnimationPaused = false;
		bool bWasMovementTickEnabled = false;
	};

	struct FSlowMotionRequest
	{
		FRichCurve Curve;
		double StartTime = 0.0;
		float Duration = 0.0f;
		int32 Priority = 0;
		TWeakObjectPtr<AActor> FullSpeedActor;
		float FullSpeedDelay = 0.0f;
		bool bAnimationDriven = false;
		TWeakObjectPtr<USkeletalMeshComponent> AnimationMesh;
		float AnimationProgress = 0.0f;
	};

	void UpdateSlowMotion();
	void UpdatePlayerClock();
	void UpdateActorEffects();
	void ApplyActorEffectDilation(const FActorEffectState& State) const;
	void ApplyHitStop(ACharacter* Character, double EndTime);
	void UpdateHitStops();
	void RestoreHitStop(const FHitStopState& State);
	void UpdateTimers();
	FGuid SetEffectTimer(UAbilitySystemComponent& AbilitySystem, FActiveGameplayEffectHandle Handle,
		ETerTimeBasis Basis, float Seconds);
	void HandleTimedEffectRemoved(const FGameplayEffectRemovalInfo& RemovalInfo, FActiveGameplayEffectHandle Handle);

	TMap<FGuid, FTimerState> Timers;
	TMap<FActiveGameplayEffectHandle, FGuid> EffectTimers;

	TMap<FGuid, FSlowMotionRequest> SlowMotionRequests;
	TWeakObjectPtr<AActor> TimePlayer;
	FTerTimeClock PlayerClock;
	double PlayerTimeSeconds = 0.0;
	double LastPlayerClockWorldTime = -1.0;
	TMap<TWeakObjectPtr<ACharacter>, FHitStopState> HitStopStates;
	TSet<TWeakObjectPtr<AActor>> CinematicHitStopSuppressedActors;
	TMap<TWeakObjectPtr<AActor>, float> OriginalActorTimeDilations;
	TArray<FActorEffectState> ActorEffects;
	float OriginalTimeDilation = 1.0f;
};
