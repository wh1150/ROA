#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "TerWeaponAirTrail.generated.h"

class UNiagaraSystem;
class UTerWeaponAirTrailComponent;

UCLASS(meta=(DisplayName="Weapon Air Trail"))
class TERENEMY_API UTerWeaponAirTrail : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	virtual FString GetNotifyName_Implementation() const override;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;

#if WITH_EDITORONLY_DATA
	UPROPERTY(EditAnywhere, Category="Editor Preview")
	TObjectPtr<UNiagaraSystem> PreviewTrailSystem;

	UPROPERTY(EditAnywhere, Category="Editor Preview")
	FName PreviewBaseSocketName = TEXT("AirTrail_Base");

	UPROPERTY(EditAnywhere, Category="Editor Preview")
	FName PreviewTipSocketName = TEXT("AirTrail_Tip");

	UPROPERTY(EditAnywhere, Category="Editor Preview", meta=(ClampMin="0.01"))
	float PreviewWidthScale = 1.0f;
#endif

private:
	UTerWeaponAirTrailComponent* FindTrailComponent(USkeletalMeshComponent* MeshComp, bool bCreateForPreview = false) const;
};