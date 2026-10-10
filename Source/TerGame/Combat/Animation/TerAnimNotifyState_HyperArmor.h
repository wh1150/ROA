#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "TerAnimNotifyState_HyperArmor.generated.h"

/** Registers a scoped attack hyper-armor multiplier for exactly this animation window. */
UCLASS(meta=(DisplayName="Ter Hyper Armor"))
class TERGAME_API UTerAnimNotifyState_HyperArmor : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Poise", meta=(ClampMin="0.0", ClampMax="1.0"))
	float Multiplier = 0.5f;

	virtual void NotifyBegin(
		USkeletalMeshComponent* MeshComp,
		UAnimSequenceBase* Animation,
		float TotalDuration,
		const FAnimNotifyEventReference& EventReference) override;

	virtual void NotifyEnd(
		USkeletalMeshComponent* MeshComp,
		UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

private:
	TMap<TWeakObjectPtr<USkeletalMeshComponent>, FTerHyperArmorHandle> ActiveHandles;
};
