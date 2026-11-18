#pragma once

#include "Curves/RichCurve.h"
#include "Misc/Guid.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerTimeControlSubsystem.generated.h"

class AActor;
class ACharacter;
class USkeletalMeshComponent;
class UCharacterMovementComponent;
class UNiagaraComponent;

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

private:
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
	void UpdateActorEffects();
	void ApplyActorEffectDilation(const FActorEffectState& State) const;
	void ApplyHitStop(ACharacter* Character, double EndTime);
	void UpdateHitStops();
	void RestoreHitStop(const FHitStopState& State);

	TMap<FGuid, FSlowMotionRequest> SlowMotionRequests;
	TMap<TWeakObjectPtr<ACharacter>, FHitStopState> HitStopStates;
	TSet<TWeakObjectPtr<AActor>> CinematicHitStopSuppressedActors;
	TMap<TWeakObjectPtr<AActor>, float> OriginalActorTimeDilations;
	TArray<FActorEffectState> ActorEffects;
	float OriginalTimeDilation = 1.0f;
};
