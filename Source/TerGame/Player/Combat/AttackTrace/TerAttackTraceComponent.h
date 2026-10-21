#pragma once

#include "Components/ActorComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Engine/HitResult.h"
#include "GameplayTagContainer.h"
#include "TerAttackTraceTypes.h"
#include "TerAttackTraceComponent.generated.h"

class USceneComponent;
class UAnimNotifyState;
class UTerAttackTraceData;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerAttackTraceHitDelegate, const FHitResult&, HitResult, FGameplayTag, ReactionStageOverride);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTerAttackTraceStartedDelegate, const FVector&, const FVector&);
DECLARE_MULTICAST_DELEGATE(FTerAttackTraceEndedDelegate);

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerAttackTraceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerAttackTraceComponent();

	UFUNCTION(BlueprintCallable, Category="Combat|Attack Trace")
	void SetWeaponMesh(USceneComponent* InWeaponMesh);

	UFUNCTION(BlueprintPure, Category="Combat|Attack Trace")
	bool IsTracing() const { return bTracing; }
	USceneComponent* GetWeaponMesh() const;

	float GetDamageMultiplier() const { return DamageMultiplier; }

	int32 GetDebugHitCount() const { return DebugHitCount; }
	// Counted once per actor per update to avoid repeated blade sample reports.
	int32 GetDebugDuplicateHitCount() const { return DebugDuplicateHitCount; }
	const FString& GetDebugTraceResult() const { return DebugTraceResult; }
	void ResetDebugHitCounts();

	UPROPERTY(BlueprintAssignable, Category="Combat|Attack Trace")
	FTerAttackTraceHitDelegate OnTraceHit;

	UPROPERTY(BlueprintAssignable, Category="Combat|Attack Trace")
	FTerAttackTraceHitDelegate OnArmorTraceHit;

	FTerAttackTraceStartedDelegate OnTraceStarted;
	FTerAttackTraceEndedDelegate OnTraceEnded;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Attack Trace")
	FTerAttackTraceDebugSettings DebugSettings;

	// A new interval replaces the active one. Only its source may update or end it.
	bool StartTrace(UTerAttackTraceData* InTraceData, UAnimNotifyState* Source = nullptr,
		const FVector& InBaseOffset = FVector::ZeroVector, const FVector& InTipOffset = FVector::ZeroVector,
		float InDamageMultiplier = 1.0f, float InPoiseMultiplier = 1.0f, FGameplayTag InReactionStageOverride = FGameplayTag());
	void UpdateTrace(UAnimNotifyState* Source = nullptr);
	void EndTrace(UAnimNotifyState* Source = nullptr);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool GetBladePositions(FVector& Base, FVector& Tip) const;
	void DrawTraceDebug(const FVector& Base, const FVector& Tip, const TArray<FVector>& CurrentPoints) const;
	void ResetTrace();

#if !UE_BUILD_SHIPPING
	FString GetDebugBladeFailure() const;
	void RecordTraceDebug(const FString& Result);
#endif

	UPROPERTY(Transient)
	TWeakObjectPtr<USceneComponent> WeaponMesh;

	UPROPERTY(Transient)
	TObjectPtr<UTerAttackTraceData> TraceData;

	TArray<FVector> PreviousPoints;
	TArray<FVector> CurrentPointsBuffer;
	TArray<FHitResult> SweepHits;
	TMap<TWeakObjectPtr<AActor>, TSet<TWeakObjectPtr<UPrimitiveComponent>>> HitComponents;
	TWeakObjectPtr<UAnimNotifyState> ActiveSource;
	TWeakObjectPtr<UTerPoiseComponent> ActivePoise;
	FTerHyperArmorHandle PoiseHandle;
	float DamageMultiplier = 1.0f;
	FGameplayTag ActiveReactionStageOverride;
	FVector BaseOffset = FVector::ZeroVector;
	FVector TipOffset = FVector::ZeroVector;
	uint32 TraceRevision = 0;
	bool bTracing = false;
	int32 DebugHitCount = 0;
	int32 DebugDuplicateHitCount = 0;
	FString DebugTraceResult = TEXT("Idle");
};
