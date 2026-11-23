#pragma once

#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "TerDropshipAnimInstance.generated.h"

/** Drives fan spin for existing dropship animation class assignments. */
USTRUCT()
struct TERGAME_API FTerDropshipAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FTerDropshipAnimInstanceProxy() = default;
	explicit FTerDropshipAnimInstanceProxy(UAnimInstance* InAnimInstance) : FAnimInstanceProxy(InAnimInstance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	float BigFanAngle = 0.0f;
	float SmallFanAngle = 0.0f;
};

/**
 * Set as the dropship mesh AnimClass.
 * Angles are degrees about component-space axes measured from the source rig; positive follows the right-hand rule.
 */
UCLASS(Transient, NotBlueprintable)
class TERGAME_API UTerDropshipAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Big fans turn this many times per second; small fans turn twice as fast. 0 stops them. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="Dropship")
	float FanTurnsPerSecond = 1.0f;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};
