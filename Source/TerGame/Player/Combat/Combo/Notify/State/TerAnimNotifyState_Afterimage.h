#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerAnimNotifyState_Afterimage.generated.h"

class UMaterialInterface;

UCLASS(meta=(DisplayName="Ter Player Afterimage"))
class TERGAME_API UTerAnimNotifyState_Afterimage : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_Afterimage();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage", meta=(ClampMin="0.01", Units="s"))
	float SpawnInterval = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage", meta=(ClampMin="0.01", Units="s"))
	float Lifetime = 0.3f;

	/** Empty uses the afterimage component's default material. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage")
	TObjectPtr<UMaterialInterface> MaterialOverride;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;

#if WITH_EDITOR
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;

private:
	void UpdatePreview(USkeletalMeshComponent* MeshComp);
#endif
};
