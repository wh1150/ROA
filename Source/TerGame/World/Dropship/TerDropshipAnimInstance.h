#pragma once

#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "TerDropshipAnimInstance.generated.h"

/** Drives the dropship bones natively (no AnimGraph): fan spin, door hinge and the two front booster pivots. */
USTRUCT()
struct TERGAME_API FTerDropshipAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FTerDropshipAnimInstanceProxy() = default;
	explicit FTerDropshipAnimInstanceProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	float BoosterAngle = 0.0f;
	float DoorAngle = 0.0f;
	float BigFanAngle = 0.0f;
	float SmallFanAngle = 0.0f;
};

/**
 * Set as the dropship mesh AnimClass (UTerDropshipComponent does this at BeginPlay).
 * Angles are degrees about component-space axes measured from the source rig; positive follows the right-hand rule.
 */
UCLASS(Transient, NotBlueprintable)
class TERGAME_API UTerDropshipAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Front booster pivot rotation from the rest pose. -32 = exhaust backward, 58 = straight down, 148 = forward. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="Dropship")
	float BoosterAngle = 0.0f;

	/** Ramp hinge rotation from the closed pose. -62 is fully open (just above the landing pad bottom). */
	UPROPERTY(Transient, BlueprintReadWrite, Category="Dropship")
	float DoorAngle = 0.0f;

	/** Big fans turn this many times per second; small fans turn twice as fast. 0 stops them. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="Dropship")
	float FanTurnsPerSecond = 1.0f;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};
