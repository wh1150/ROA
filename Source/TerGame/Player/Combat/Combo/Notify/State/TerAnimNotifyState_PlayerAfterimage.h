#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "VFX/TerAfterimageTypes.h"
#include "TerAnimNotifyState_PlayerAfterimage.generated.h"

class UMaterialInterface;
class UNiagaraSystem;
class UTerAfterimagePreset;

UCLASS(meta=(DisplayName="Ter Player Afterimage"))
class TERGAME_API UTerAnimNotifyState_PlayerAfterimage : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UTerAnimNotifyState_PlayerAfterimage();

	/** 지정하면 프리셋 값을 씁니다. 비우면 아래에 직접 넣은 값을 씁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage")
	TObjectPtr<UTerAfterimagePreset> Preset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage", meta=(EditCondition="Preset == nullptr"))
	ETerAfterimageType Type = ETerAfterimageType::Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage", meta=(ClampMin="0.01", Units="s", EditCondition="Preset == nullptr"))
	float SpawnInterval = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage", meta=(ClampMin="0.01", Units="s", EditCondition="Preset == nullptr"))
	float Lifetime = 0.3f;

	/** Empty uses the afterimage component's default material. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage",
		meta=(EditCondition="Preset == nullptr && Type == ETerAfterimageType::Mesh"))
	TObjectPtr<UMaterialInterface> MaterialOverride;

	/** Empty uses the afterimage component's body Niagara system. Additional parts and weapons keep the component's systems. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage",
		meta=(EditCondition="Preset == nullptr && Type == ETerAfterimageType::Niagara"))
	TObjectPtr<UNiagaraSystem> NiagaraOverride;

	/** Mesh 전용. 각 잔상의 본체가 이 Niagara로 흩어지며 사라집니다. 비우면 머티리얼로만 사라집니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage",
		meta=(EditCondition="Preset == nullptr && Type == ETerAfterimageType::Mesh"))
	TObjectPtr<UNiagaraSystem> DissolveNiagara;

	/** 잔상 생성 후 Dissolve Niagara가 시작되는 시간입니다. Lifetime보다 크면 Lifetime에 맞춰 시작합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage",
		meta=(ClampMin="0.0", Units="s", EditCondition="Preset == nullptr && Type == ETerAfterimageType::Mesh && DissolveNiagara != nullptr"))
	float DissolveStartTime = 0.3f;

	/** The preset's settings, or the values set on this notify when no preset is assigned. */
	FTerAfterimageSettings GetSettings() const;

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
