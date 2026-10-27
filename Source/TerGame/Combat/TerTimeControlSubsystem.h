#pragma once

#include "Curves/RichCurve.h"
#include "Misc/Guid.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerTimeControlSubsystem.generated.h"

class AActor;
class ACharacter;
class USkeletalMeshComponent;
class UCharacterMovementComponent;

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
	void CancelSlowMotion(const FGuid& Handle);

	/** Scales base duration by applied poise damage and global settings. Overlaps extend each character's real-time deadline. */
	void RequestHitStop(AActor* Attacker, AActor* Victim, float Duration, float PoiseDamage);
	void CancelHitStop(AActor* Actor);

private:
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
	};

	void UpdateSlowMotion();
	void ApplyHitStop(ACharacter* Character, double EndTime);
	void UpdateHitStops();
	void RestoreHitStop(const FHitStopState& State);

	TMap<FGuid, FSlowMotionRequest> SlowMotionRequests;
	TMap<TWeakObjectPtr<ACharacter>, FHitStopState> HitStopStates;
	TMap<TWeakObjectPtr<AActor>, float> OriginalActorTimeDilations;
	float OriginalTimeDilation = 1.0f;
};
