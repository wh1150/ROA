#pragma once

#include "Camera/CameraModifier.h"
#include "Camera/Effect/TerCameraEffect.h"
#include "TerCameraModifier_Effects.generated.h"

class AActor;

/** Applies all active non-shake gameplay camera effects once to the input POV. */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraModifier_Effects : public UCameraModifier
{
	GENERATED_BODY()

public:
	UTerCameraModifier_Effects(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	void SetEffectSet(const UTerCameraEffectSet* InEffectSet);
	bool PlayEffect(FGameplayTag EffectTag, AActor* Instigator);
	void ClearEffects();
	void SetCinematicBlocked(bool bBlocked);

	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<const UTerCameraEffectSet> EffectSet;

	TMap<FGameplayTag, TWeakObjectPtr<AActor>> EffectInstigators;
	FTerCameraEffectRuntime Runtime;
};
