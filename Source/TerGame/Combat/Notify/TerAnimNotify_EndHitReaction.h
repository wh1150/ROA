#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_EndHitReaction.generated.h"

/** Releases player Medium/Large/Falldown hit stun without stopping the recovery animation. */
UCLASS(meta=(DisplayName="Ter End Hit Reaction"))
class TERGAME_API UTerAnimNotify_EndHitReaction : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_EndHitReaction();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual void BranchingPointNotify(FBranchingPointNotifyPayload& Payload) override;
};
