#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "TerAnimNotify_PlayerGameplayEvent.generated.h"

/** Sends a configured Gameplay Event from a player montage to its owning actor. */
UCLASS(meta=(DisplayName="Ter Player Gameplay Event"))
class TERGAME_API UTerAnimNotify_PlayerGameplayEvent : public UAnimNotify
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Player|GameplayEvent",
		meta=(Categories="Ter.Interaction,Ter.Item"))
	FGameplayTag EventTag;

	virtual FString GetNotifyName_Implementation() const override;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
