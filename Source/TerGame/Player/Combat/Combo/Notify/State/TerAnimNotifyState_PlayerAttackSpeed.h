#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_PlayerAttackSpeed.generated.h"

UCLASS(meta=(DisplayName="Ter Attack Speed"))
class TERGAME_API UTerAnimNotifyState_PlayerAttackSpeed : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	/** 0 keeps the authored rate; 1 applies the full attack speed multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Speed", meta=(ClampMin="0.0", ClampMax="1.0"))
	float Influence = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Speed", meta=(ClampMin="0.0", Units="s"))
	float BlendInDuration = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Speed", meta=(ClampMin="0.0", Units="s"))
	float BlendOutDuration = 0.05f;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
