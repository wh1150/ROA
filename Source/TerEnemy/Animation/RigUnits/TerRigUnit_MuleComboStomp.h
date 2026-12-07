#pragma once

#include "Units/Highlevel/RigUnit_HighlevelBase.h"
#include "TerRigUnit_MuleComboStomp.generated.h"

namespace Ter::MuleRig::ComboStomp
{
	inline constexpr double WeightTransfer = 0.105;
	inline constexpr double FirstImpact = 0.845;
	inline constexpr double ImpactTimes[] = {FirstImpact, FirstImpact + 0.50, FirstImpact + 1.27};
	inline constexpr int32 Finisher = UE_ARRAY_COUNT(ImpactTimes) - 1;
	inline constexpr double HeavyImpact = ImpactTimes[Finisher];
	inline constexpr double End = HeavyImpact + 2.95;
	inline constexpr bool IsRight(int32 Beat) { return Beat % 2 == 0; }
	FTransform BodyPose(double Time);
	FVector RearFootOffset(int32 FootIndex, double Time);
	double SupportLoad(double Time);
	double RightArmLoad(double Time);
}

/** Apply one arm's strike after terrain adaptation, before the mechanical hinge solver. */
USTRUCT(meta = (DisplayName = "MULE Combo Stomp Foot", Category = "Ter|MULE"))
struct TERENEMY_API FRigUnit_MuleComboStompFoot : public FRigUnit_HighlevelBase
{
	GENERATED_BODY()
	RIGVM_METHOD()
	virtual void Execute() override;

	/** Existing terrain-adapted target in rig space. */
	UPROPERTY(meta = (Input)) FTransform Grounded = FTransform::Identity;
	/** Ground contact fixed at the start of the attack, in rig space. */
	UPROPERTY(meta = (Input)) FVector Contact = FVector::ZeroVector;
	/** Seconds since the first windup; negative outside the combo. */
	UPROPERTY(meta = (Input)) double Time = -1.0;
	/** The sweep borrows the regular strokes before its lunge. */
	UPROPERTY(meta = (Input)) double SweepTime = -1.0;
	/** Selects strikes made with the right arm. */
	UPROPERTY(meta = (Input)) bool bRight = false;
	/** Toe-tip target for the constrained leg solver. */
	UPROPERTY(meta = (Output)) FTransform Result = FTransform::Identity;
};
