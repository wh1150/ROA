#pragma once

#include "Components/SceneComponent.h"
#include "TerGuardEffectComponent.generated.h"

class UNiagaraSystem;

UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerGuardEffectComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Guard")
	void PlayGuardEffect(bool bPerfectGuard, const FRotator& FacingRotation);

	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Guard")
	void PlayGuardBreakEffect(const FRotator& FacingRotation);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Guard")
	TObjectPtr<UNiagaraSystem> GuardHitEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Guard")
	TObjectPtr<UNiagaraSystem> PerfectGuardEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Guard")
	TObjectPtr<UNiagaraSystem> GuardBreakEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Combat|Guard")
	FRotator EffectRotationOffset = FRotator(0.0, -90.0, 0.0);

private:
	void PlayEffect(UNiagaraSystem* Effect, const FRotator& FacingRotation);
};
