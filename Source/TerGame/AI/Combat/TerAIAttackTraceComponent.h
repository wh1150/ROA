#pragma once

#include "Components/ActorComponent.h"
#include "Engine/HitResult.h"
#include "AI/Combat/TerAIAttackTraceData.h"
#include "CollisionShape.h"
#include "GameplayTagContainer.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerAIAttackTraceComponent.generated.h"

class UAIAttackTraceData;
class UAnimNotifyState;
class USceneComponent;
class USkeletalMeshComponent;
enum class EVisibilityBasedAnimTickOption : uint8;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FAIAttackTraceHitDelegate, const FHitResult&, Hit,
	FName, HitId, bool, bCanBeGuarded, FGameplayTag, ReactionStageOverride);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAIAttackTraceWindowDelegate, bool, bActive);

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UAIAttackTraceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAIAttackTraceComponent();

	UFUNCTION(BlueprintCallable, Category="AI|Attack Trace")
	void SetTraceMesh(USceneComponent* InTraceMesh);

	// The attack Ability owns permission; notifies only own their trace interval.
	UFUNCTION(BlueprintCallable, Category="AI|Attack Trace")
	void BeginAttack();

	UFUNCTION(BlueprintCallable, Category="AI|Attack Trace")
	void EndAttack();

	// InRehitInterval > 0 lets the same actor be hit again after that many seconds within one trace window.
	UFUNCTION(BlueprintCallable, Category="AI|Attack Trace")
	bool StartTrace(UAIAttackTraceData* InTraceData, UAnimNotifyState* Source, FName HitId,
		const FVector& InBaseOffset, const FVector& InTipOffset,
		float InRehitInterval = 0.0f, FGameplayTag InReactionStageOverride = FGameplayTag());

	UFUNCTION(BlueprintCallable, Category="AI|Attack Trace")
	void UpdateTrace(UAnimNotifyState* Source);

	UFUNCTION(BlueprintCallable, Category="AI|Attack Trace")
	void EndTrace(UAnimNotifyState* Source);

	UFUNCTION(BlueprintPure, Category="AI|Attack Trace")
	bool IsTracing() const { return bTracing; }

	// Attack tag of the active trace notify. Read it synchronously inside OnTraceHit.
	UFUNCTION(BlueprintPure, Category="AI|Attack Trace")
	FGameplayTag GetActiveAttackTag() const { return ActiveAttackTag; }
	const FTerHitVFXRequest& GetHitVFX() const { return ActiveHitVFX; }
	// Damage overrides of the active trace notify; unset inherits the attack default. Read inside OnTraceHit.
	TOptional<float> GetActiveDamageOverride() const { return ActiveDamageOverride; }
	TOptional<float> GetActivePoiseDamageOverride() const { return ActivePoiseDamageOverride; }

	UFUNCTION(BlueprintPure, Category="AI|Attack Trace")
	bool IsCurrentTraceGuardable() const { return bTracing && TraceData && TraceData->bCanBeGuarded; }

	UPROPERTY(BlueprintAssignable, Category="AI|Attack Trace")
	FAIAttackTraceHitDelegate OnTraceHit;

	UPROPERTY(BlueprintAssignable, Category="AI|Attack Trace")
	FAIAttackTraceWindowDelegate OnTraceWindowChanged;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI|Attack Trace|Debug")
	bool bShowDebug = false;

	// Bosses keep the component's debug checkbox authoritative across all notify windows.
	UPROPERTY()
	bool bUseNotifyDebug = true;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FActiveTracePart
	{
		FAIAttackTracePart Definition;
		FCollisionShape Shape;
		int32 FirstSample = 0;
	};

	USceneComponent* ResolveTraceMesh(const UAIAttackTraceData* InTraceData) const;
	bool GetTracePositions(const FActiveTracePart& Part, FVector& Base, FVector& Tip, FQuat& Rotation) const;
	void ResetTrace();
	void RestoreAnimationTickOption();

	UPROPERTY(Transient)
	TWeakObjectPtr<USceneComponent> TraceMesh;

	UPROPERTY(Transient)
	TWeakObjectPtr<USceneComponent> ActiveTraceMesh;

	UPROPERTY(Transient)
	TObjectPtr<UAIAttackTraceData> TraceData;

	UPROPERTY(Transient)
	TWeakObjectPtr<USkeletalMeshComponent> SavedAnimationMesh;

	TWeakObjectPtr<UAnimNotifyState> ActiveSource;
	TArray<FActiveTracePart, TInlineAllocator<4>> ActiveParts;
	TArray<FVector, TInlineAllocator<32>> PreviousPoints;
	TArray<FHitResult> SweepHits;
	// Actor -> world time of its last hit in this trace window.
	TMap<TWeakObjectPtr<AActor>, double> HitActors;
	float RehitInterval = 0.0f;
	FName ActiveHitId;
	FGameplayTag ActiveReactionStageOverride;
	FGameplayTag ActiveAttackTag;
	TOptional<float> ActiveDamageOverride;
	TOptional<float> ActivePoiseDamageOverride;
	UPROPERTY(Transient)
	FTerHitVFXRequest ActiveHitVFX;
	FVector BaseOffset = FVector::ZeroVector;
	FVector TipOffset = FVector::ZeroVector;
	uint32 TraceRevision = 0;
	EVisibilityBasedAnimTickOption SavedAnimationTickOption{};
	bool bAnimationTickOptionSaved = false;
	bool bAttackEnabled = false;
	bool bTracing = false;
};
