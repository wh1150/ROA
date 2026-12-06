#pragma once

#include "ControlRigComponent.h"
#include "Rigs/RigHierarchyPose.h"
#include "TerMuleControlRigComponent.generated.h"

/** Samples the bulldozer's stateful leg rig on its authored clock. */
UCLASS()
class UTerMuleControlRigComponent : public UControlRigComponent
{
	GENERATED_BODY()

public:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	FRigPose PreviousPose;
	FRigPose NextPose;
	int32 LastSample = INDEX_NONE;
	float CancelBlend = 0.0f;
};
