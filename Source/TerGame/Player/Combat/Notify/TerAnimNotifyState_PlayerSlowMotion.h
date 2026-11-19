#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Curves/CurveFloat.h"
#include "Misc/Guid.h"
#include "TerAnimNotifyState_PlayerSlowMotion.generated.h"

UCLASS(meta=(DisplayName="Ter Player Slow Motion"))
class TERGAME_API UTerAnimNotifyState_PlayerSlowMotion : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_PlayerSlowMotion();

	/** X: normalized animation-window progress (0-1). Y: world speed multiplier (0.01-1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Slow Motion")
	FRuntimeFloatCurve SlowMotionCurve;

	/** Higher priority wins; equal priorities use the slowest multiplier. The player stays at full speed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Player Slow Motion")
	int32 Priority = 0;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual void BranchingPointNotifyBegin(FBranchingPointNotifyPayload& Payload) override;
	virtual void BranchingPointNotifyTick(FBranchingPointNotifyPayload& Payload, float FrameDeltaTime) override;
	virtual void BranchingPointNotifyEnd(FBranchingPointNotifyPayload& Payload) override;

private:
	struct FActiveSlowMotion
	{
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		int32 MontageInstanceId = INDEX_NONE;
		FGuid Handle;
	};

	int32 FindActiveRequest(USkeletalMeshComponent* MeshComp, const FAnimNotifyEventReference& EventReference) const;
	TArray<FActiveSlowMotion> ActiveRequests;
};
