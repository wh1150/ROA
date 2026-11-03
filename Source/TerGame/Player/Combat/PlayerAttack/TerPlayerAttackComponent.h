#pragma once

#include "Components/ActorComponent.h"
#include "BoneContainer.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Engine/HitResult.h"
#include "GameplayTagContainer.h"
#include "TerPlayerAttackTypes.h"
#include "TerPlayerAttackComponent.generated.h"

class USceneComponent;
class UAnimNotifyState;
class UTerAttackTraceData;
class UMaterialInterface;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FTerPlayerAttackHitDelegate, const FHitResult&, HitResult, FGameplayTag, ReactionStageOverride, ETerHitStopOverride, HitStopOverride);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTerPlayerAttackStartedDelegate, const FVector&, const FVector&);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTerPlayerAttackSampledDelegate, const FVector&, const FVector&);
DECLARE_MULTICAST_DELEGATE(FTerPlayerAttackEndedDelegate);

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerAttackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPlayerAttackComponent();

	UFUNCTION(BlueprintCallable, Category="Combat|Attack Trace")
	void SetWeaponMesh(USceneComponent* InWeaponMesh);

	UFUNCTION(BlueprintPure, Category="Combat|Attack Trace")
	bool IsTracing() const { return bTracing; }
	USceneComponent* GetWeaponMesh() const;

	float GetDamageMultiplier() const { return DamageMultiplier; }
	UMaterialInterface* GetScarMaterial() const { return ActiveScarMaterial.Get(); }
	bool IsScarSuppressed() const { return bScarSuppressed; }

	int32 GetDebugHitCount() const { return DebugHitCount; }
	// Counted once per actor per update to avoid repeated blade sample reports.
	int32 GetDebugDuplicateHitCount() const { return DebugDuplicateHitCount; }
	const FString& GetDebugTraceResult() const { return DebugTraceResult; }
	void ResetDebugHitCounts();

	UPROPERTY(BlueprintAssignable, Category="Combat|Attack Trace")
	FTerPlayerAttackHitDelegate OnTraceHit;

	UPROPERTY(BlueprintAssignable, Category="Combat|Attack Trace")
	FTerPlayerAttackHitDelegate OnArmorTraceHit;

	FTerPlayerAttackStartedDelegate OnTraceStarted;
	// Source-animation blade positions, including the interval's start and final sample.
	FTerPlayerAttackSampledDelegate OnBladeSampled;
	FTerPlayerAttackEndedDelegate OnTraceEnded;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Attack Trace")
	FTerPlayerAttackDebugSettings DebugSettings;

	// A new interval replaces the active one. Only its source may update or end it.
	bool StartTrace(const FTerPlayerAttackRequest& Request);
	void UpdateTrace(UAnimNotifyState* Source, const FAnimNotifyEventReference& EventReference);
	void EndTrace(UAnimNotifyState* Source = nullptr, const FAnimNotifyEventReference* EventReference = nullptr);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool GetBladePositions(FVector& Base, FVector& Tip) const;
	bool InitializeAnimationSampling(const FTerPlayerAttackRequest& Request);
	bool EvaluateBladePositions(float AnimationTime, FVector& Base, FVector& Tip) const;
	bool GetAnimationTime(const FAnimNotifyEventReference& EventReference, float& AnimationTime) const;
	bool MatchesNotify(UAnimNotifyState* Source, const FAnimNotifyEventReference& EventReference) const;
	void SampleTraceUntil(float AnimationTime, bool bIncludeEnd);
	void SweepBlade(const FVector& Base, const FVector& Tip);
	void SweepArea();
	void ProcessHits(const TArray<FHitResult>& Hits);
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
	TArray<FHitResult> SampleHits;
	ETerPlayerAttackShape AttackShape = ETerPlayerAttackShape::WeaponTrace;
	FTransform LocalAreaTransform = FTransform::Identity;
	FTransform PreviousAreaTransform = FTransform::Identity;
	FVector AreaBoxSize = FVector(200.0f);
	float AreaSphereRadius = 100.0f;
	TMap<TWeakObjectPtr<AActor>, TSet<TWeakObjectPtr<UPrimitiveComponent>>> HitComponents;
	TWeakObjectPtr<UAnimNotifyState> ActiveSource;
	TWeakObjectPtr<USkeletalMeshComponent> AnimationMesh;
	TWeakObjectPtr<UAnimSequenceBase> TraceAnimation;
	FBoneContainer PoseBones;
	FCompactPoseBoneIndex AttachBoneIndex;
	FTransform AttachSocketTransform;
	FTransform WeaponRelativeTransform;
	FVector LocalBase = FVector::ZeroVector;
	FVector LocalTip = FVector::ZeroVector;
	float TraceStartTime = 0.0f;
	float TraceEndTime = 0.0f;
	float LastSampleTime = 0.0f;
	int32 NextSampleIndex = 1;
	int32 NotifyInstanceId = INDEX_NONE;
	int32 MontageInstanceId = INDEX_NONE;
	TWeakObjectPtr<UTerPoiseComponent> ActivePoise;
	FTerHyperArmorHandle PoiseHandle;
	float DamageMultiplier = 1.0f;
	FGameplayTag ActiveReactionStageOverride;
	ETerHitStopOverride ActiveHitStopOverride = ETerHitStopOverride::UseAttack;
	FVector BaseOffset = FVector::ZeroVector;
	FVector TipOffset = FVector::ZeroVector;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ActiveScarMaterial;
	bool bScarSuppressed = false;
	uint32 TraceRevision = 0;
	bool bTracing = false;
	int32 DebugHitCount = 0;
	int32 DebugDuplicateHitCount = 0;
	FString DebugTraceResult = TEXT("Idle");
};
