#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_PlayerEndHitReaction.generated.h"

/** Releases player Medium/Large/Falldown hit stun without stopping the recovery animation. */
UCLASS(meta=(DisplayName="Ter End Hit Reaction"))
class TERGAME_API UTerAnimNotify_PlayerEndHitReaction : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_PlayerEndHitReaction();

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual void BranchingPointNotify(FBranchingPointNotifyPayload& Payload) override;
};
