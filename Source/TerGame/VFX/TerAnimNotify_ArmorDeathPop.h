#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_ArmorDeathPop.generated.h"

/** Small internal blast on one bone during the malfunction, before the final explosion. */
UCLASS(meta=(DisplayName="Armored Walker Pop"))
class TERGAME_API UTerAnimNotify_ArmorDeathPop : public UAnimNotify
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Armor VFX") FName Socket = TEXT("spine_04");
	UPROPERTY(EditAnywhere, Category="Armor VFX", meta=(ClampMin="0.01")) float Scale = 0.2f;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
