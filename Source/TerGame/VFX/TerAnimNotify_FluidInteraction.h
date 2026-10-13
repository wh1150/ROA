#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "TerAnimNotify_FluidInteraction.generated.h"

class UTerFluidInteractionProfile;

UCLASS(meta=(DisplayName="Ter Fluid Interaction"))
class TERGAME_API UTerAnimNotify_FluidInteraction : public UAnimNotify
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FluidNinja") TObjectPtr<UTerFluidInteractionProfile> Profile;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FluidNinja") FName SocketName;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
