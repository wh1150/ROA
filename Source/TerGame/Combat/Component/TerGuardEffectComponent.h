#pragma once

#include "Components/SceneComponent.h"
#include "TerGuardEffectComponent.generated.h"

class UNiagaraSystem;
class UTerGuardMotionData;

UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerGuardEffectComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Guard")
	void PlayGuardEffect(const UTerGuardMotionData* GuardMotion, bool bPerfectGuard, const FRotator& FacingRotation, bool bMovingParryAttack = false, bool bRangedParryAttack = false);

	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Guard")
	void PlayGuardBreakEffect(const UTerGuardMotionData* GuardMotion, const FRotator& FacingRotation);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Combat|Guard")
	FRotator EffectRotationOffset = FRotator(0.0, -90.0, 0.0);

private:
	void PlayEffect(UNiagaraSystem* Effect, const FRotator& FacingRotation);
};
