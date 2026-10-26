#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_FluidTrail.generated.h"

class UTerFluidInteractionProfile;
class UTerFluidInteractionComponent;
class UTerFluidTrailPath;

/** Anchor a tapered wake at impact, following the fist and recovering from its wide base. */
UCLASS(meta=(DisplayName="Ter Fluid Trail"))
class TERGAME_API UTerAnimNotifyState_FluidTrail : public UAnimNotifyState
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FluidNinja") TObjectPtr<UTerFluidInteractionProfile> Profile;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FluidNinja") FName SocketName;
	/** Optional pre-authored curve. Empty retains the existing impact-to-fist trail. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="FluidNinja") TObjectPtr<UTerFluidTrailPath> AuthoredPath;
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
private:
	static UTerFluidInteractionComponent* TrailEndpoint(USkeletalMeshComponent* Mesh);
};
