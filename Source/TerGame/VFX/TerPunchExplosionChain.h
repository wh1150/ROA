#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "TerPunchExplosionChain.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;
class UBossInchPunchAbility;

// A transient cosmetic chain. Its transform and full box dimensions come from the damage ability.
UCLASS(Blueprintable)
class TERGAME_API ATerPunchExplosionChain : public AActor
{
	GENERATED_BODY()
public:
	ATerPunchExplosionChain();

	UPROPERTY(EditDefaultsOnly, Category="Explosion")
	TObjectPtr<UNiagaraSystem> ExplosionSystem;

	UPROPERTY(EditDefaultsOnly, Category="Explosion", meta=(ClampMin="1", ClampMax="32"))
	int32 ExplosionCount = 6;

	UPROPERTY(EditDefaultsOnly, Category="Explosion", meta=(ClampMin="0", Units="s"))
	float SpreadDuration = 0.2f;

	// Lateral/vertical center scatter as a fraction of the corresponding full box dimension.
	UPROPERTY(EditDefaultsOnly, Category="Explosion", meta=(ClampMin="0", ClampMax="0.5"))
	float PositionSpreadFraction = 0.2f;

	// Jitter the planned times before sorting; nearby bursts can swap order. The hand burst stays first.
	UPROPERTY(EditDefaultsOnly, Category="Explosion", meta=(ClampMin="0", Units="s"))
	float TimeJitter = 0.08f;

	// Authored main burst diameter at User.ExplosionSize=1. Decorative smoke/sparks can extend beyond it.
	UPROPERTY(EditDefaultsOnly, Category="Explosion", meta=(ClampMin="1", Units="cm"))
	float ReferenceBurstDiameter = 40.0f;

	UFUNCTION(BlueprintCallable, Category="Explosion")
	void Start(const FVector& FullBoxSize);
	UFUNCTION(BlueprintCallable, Category="Explosion")
	void ScheduleSound(FGameplayTag SoundTag, USceneComponent* Component, FName SocketName, float Delay);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FPlannedExplosion
	{
		FVector Position;
		float Diameter;
		float Time;
	};
	TArray<FPlannedExplosion, TInlineAllocator<32>> Plan;
	float PlanStartTime = 0.0f;
	void SpawnNext();
	UFUNCTION() void OnExplosionFinished(UNiagaraComponent* Component);
	FVector BoxSize = FVector::OneVector;
	FTimerHandle ExplosionTimer;
	FTimerHandle SoundTimer;
	int32 NextIndex = 0;
	int32 ActiveEffects = 0;
	int32 Count = 0;
};

// Preview actors without an ASC use the same ability defaults; real bosses are driven by the GA.
UCLASS(meta=(DisplayName="Ter Punch Explosion Preview"))
class TERGAME_API UTerAnimNotify_PunchExplosionPreview : public UAnimNotify
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Explosion")
	TSubclassOf<UBossInchPunchAbility> ExplosionAbility;
	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
