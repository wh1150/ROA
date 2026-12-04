#pragma once

#include "Components/ActorComponent.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Engine/HitResult.h"
#include "GameplayTagContainer.h"
#include "TerPlayerAttackTypes.h"
#include "TransformMotion/TerBladePoseSampler.h"
#include "TerPlayerAttackComponent.generated.h"

class USceneComponent;
class UAnimNotifyState;
class UTerAttackTraceData;
class UMaterialInterface;
class UPrimitiveComponent;
class UTerBulletTimeNiagaraComponent;
class UTerAttackVFXProfile;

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
	const FTerHitVFXRequest& GetHitVFX() const { return ActiveHitVFX; }
	UMaterialInterface* GetScarMaterial() const { return ActiveScarMaterial.Get(); }
	bool IsScarSuppressed() const { return bScarSuppressed; }
	void ConfirmScratchHit(AActor* Target);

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

	/** 무기의 AttackHitVFX 컴포넌트에 Profile이 없을 때 사용할 예비 타격 VFX DA입니다. 무기 DA가 있으면 해당 DA를 우선 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Hit VFX")
	TObjectPtr<UTerAttackVFXProfile> DefaultAttackVFXProfile;

	// A new interval replaces the active one. Only its source may update or end it.
	bool StartTrace(const FTerPlayerAttackRequest& Request);
	void UpdateTrace(UAnimNotifyState* Source, const FAnimNotifyEventReference& EventReference);
	void EndTrace(UAnimNotifyState* Source = nullptr, const FAnimNotifyEventReference* EventReference = nullptr);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool GetBladePositions(FVector& Base, FVector& Tip) const;
	bool MatchesNotify(UAnimNotifyState* Source, const FAnimNotifyEventReference& EventReference) const;
	void SampleTraceUntil(float AnimationTime, bool bIncludeEnd);
	void SweepBlade(const FVector& Base, const FVector& Tip);
	void SweepArea();
	void ProcessHits(const TArray<FHitResult>& Hits);
	void UpdateScratchContacts();
	void FlushScratchContacts(bool bFinishAll = false);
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
	struct FScratchContact
	{
		TWeakObjectPtr<UPrimitiveComponent> HitComponent;
		TWeakObjectPtr<UTerBulletTimeNiagaraComponent> Effect;
		FName BoneName;
		FTransform SpawnTransform = FTransform::Identity;
		FVector PreviousLocalPosition = FVector::ZeroVector;
		float Length = 0.0f;
		float SentLength = -1.0f;
		int32 SampleIndex = INDEX_NONE;
		bool bSeen = false;
		bool bSpawnAttempted = false;
	};
	TSet<TWeakObjectPtr<AActor>> ScratchTargets;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FScratchContact> ScratchContacts;
	TArray<FScratchContact> FinishedScratchContacts;
	TArray<int32> ScratchHitSampleIndices;
	ETerPlayerAttackShape AttackShape = ETerPlayerAttackShape::WeaponTrace;
	TWeakObjectPtr<USceneComponent> AreaMesh;
	FTransform LocalAreaTransform = FTransform::Identity;
	FTransform PreviousAreaTransform = FTransform::Identity;
	FVector AreaBoxSize = FVector(200.0f);
	float AreaSphereRadius = 100.0f;
	TMap<TWeakObjectPtr<AActor>, TSet<TWeakObjectPtr<UPrimitiveComponent>>> HitComponents;
	TWeakObjectPtr<UAnimNotifyState> ActiveSource;
	// Source-animation blade pose for this interval; shared implementation with the weapon trail.
	FTerBladePoseSampler BladeSampler;
	int32 NotifyInstanceId = INDEX_NONE;
	int32 MontageInstanceId = INDEX_NONE;
	TWeakObjectPtr<UTerPoiseComponent> ActivePoise;
	FTerHyperArmorHandle PoiseHandle;
	float DamageMultiplier = 1.0f;
	UPROPERTY(Transient)
	FTerHitVFXRequest ActiveHitVFX;
	UPROPERTY(Transient)
	FTerHitVFXEntry ActiveHitVFXSettings;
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
