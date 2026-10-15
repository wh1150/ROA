#pragma once

#include "Components/SceneComponent.h"
#include "TerGuardEffectComponent.generated.h"

class UNiagaraSystem;
class USoundBase;

UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerGuardEffectComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Guard")
	void PlayGuardEffect(bool bPerfectGuard, const FRotator& FacingRotation);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Guard")
	TObjectPtr<UNiagaraSystem> GuardHitEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Guard")
	TObjectPtr<UNiagaraSystem> PerfectGuardEffect = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Guard|Sound")
	TObjectPtr<USoundBase> GuardHitSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Combat|Guard|Sound")
	TObjectPtr<USoundBase> PerfectGuardSound = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Combat|Guard")
	FRotator EffectRotationOffset = FRotator(0.0, -90.0, 0.0);
};
