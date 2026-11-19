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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage|Timing", meta=(EditCondition="Preset == nullptr"))
	FTerTimeValue SpawnTiming = {0.05f, ETerTimeBasis::World};

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage|Timing", meta=(EditCondition="Preset == nullptr"))
	FTerTimeValue LifetimeTiming = {0.3f, ETerTimeBasis::World};

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage|Legacy",
		meta=(DisplayName="Time Basis (Legacy)", ToolTip="이전 값 확인용입니다. 런타임에서 사용하지 않습니다.", EditCondition="Preset == nullptr"))
	ETerTimeBasis TimeBasis = ETerTimeBasis::World;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage|Legacy",
		meta=(DisplayName="Spawn Interval (Legacy)", ToolTip="이전 값 확인용입니다. 런타임에서 사용하지 않습니다.", ClampMin="0.01", Units="s", EditCondition="Preset == nullptr"))
	float SpawnInterval = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage|Legacy",
		meta=(DisplayName="Lifetime (Legacy)", ToolTip="이전 값 확인용입니다. 런타임에서 사용하지 않습니다.", ClampMin="0.01", Units="s", EditCondition="Preset == nullptr"))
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

	/** 수명과 같은 시간 기준입니다. 수명보다 크면 수명에 맞춰 시작합니다. */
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
