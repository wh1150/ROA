#pragma once

#include "GameplayCueNotify_Actor.h"
#include "TerGameplayCueAttachedLoop.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;

USTRUCT(BlueprintType)
struct FTerCueAttachedEffect
{
	GENERATED_BODY()
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName Name;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TObjectPtr<UNiagaraSystem> System;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName Socket;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FVector Offset = FVector::ZeroVector;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FRotator Rotation = FRotator::ZeroRotator;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FVector Scale = FVector::OneVector;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TArray<FName> DisabledEmitters;
};

/** Data-only Blueprint cues for attached effects sharing one start/stop lifetime. */
UCLASS(Blueprintable)
class TERGAME_API ATerGameplayCueAttachedLoop : public AGameplayCueNotify_Actor
{
	GENERATED_BODY()
public:
	ATerGameplayCueAttachedLoop();
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Attached Effects", meta=(TitleProperty="Name"))
	TArray<FTerCueAttachedEffect> Effects;
	virtual bool WhileActive_Implementation(AActor* Target, const FGameplayCueParameters& Parameters) override;
	virtual bool OnRemove_Implementation(AActor* Target, const FGameplayCueParameters& Parameters) override;
	virtual bool Recycle() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	void StopEffects();
	UPROPERTY(Transient) TArray<TObjectPtr<UNiagaraComponent>> ActiveEffects;
};
