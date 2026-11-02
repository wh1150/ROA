#pragma once

#include "AnimNotify_PlayNiagaraEffect.h"
#include "TerAnimNotify_BurstNiagara.generated.h"

class UTerBurstSlotUpgradeModuleData;

UCLASS(meta=(DisplayName="Ter Burst Niagara"))
class TERGAME_API UTerAnimNotify_BurstNiagara : public UAnimNotify_PlayNiagaraEffect
{
	GENERATED_BODY()

public:
#if WITH_EDITORONLY_DATA
	UPROPERTY(EditAnywhere, Category="Preview")
	TObjectPtr<UTerBurstSlotUpgradeModuleData> PreviewModule;
#endif

protected:
	virtual UFXSystemComponent* SpawnEffect(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation) override;
};
