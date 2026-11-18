#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "TerAnimNotify_QTECue.generated.h"

/**
 * Marks a QTE moment in an animation. In game worlds it only broadcasts the owning actor and CueTag;
 * a consumer (training demo, cinematic action) decides whether to start a QTE gate.
 */
UCLASS(meta=(DisplayName="Ter QTE Cue"))
class TERGAME_API UTerAnimNotify_QTECue : public UAnimNotify
{
	GENERATED_BODY()

public:
	UTerAnimNotify_QTECue();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="QTE", meta=(Categories="Ter.QTE.Cue"))
	FGameplayTag CueTag;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
