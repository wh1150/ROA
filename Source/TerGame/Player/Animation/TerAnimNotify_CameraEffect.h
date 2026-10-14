#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "TerAnimNotify_CameraEffect.generated.h"

/** Sends a named camera effect from the montage owner's game-world actor. */
UCLASS(meta=(DisplayName="Ter Camera Effect"))
class TERGAME_API UTerAnimNotify_CameraEffect : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(Categories="Ter.Camera.Effect"))
	FGameplayTag EffectTag;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void Notify(
		USkeletalMeshComponent* MeshComp,
		UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
