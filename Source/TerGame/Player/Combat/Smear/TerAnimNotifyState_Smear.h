#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_Smear.generated.h"

class UActorComponent;
class UTerSmearEffectPreset;
class UTerSmearTargetPreset;

/** Base for the Blueprint notify that drives Dynamic Smears from preset data assets. */
UCLASS(Abstract, meta=(DisplayName="Ter Smear"))
class TERGAME_API UTerAnimNotifyState_Smear : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear")
	TObjectPtr<UTerSmearTargetPreset> TargetPreset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Smear")
	TObjectPtr<UTerSmearEffectPreset> EffectPreset;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

protected:
	/** One component per target tag, falling back to the first SmearComponentClass component. */
	UFUNCTION(BlueprintPure, Category="Smear")
	TArray<UActorComponent*> GetSmearComponents(USkeletalMeshComponent* MeshComp) const;

	UPROPERTY(EditDefaultsOnly, Category="Smear")
	TSubclassOf<UActorComponent> SmearComponentClass;
};
