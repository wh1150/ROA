#pragma once

#include "Components/SceneComponent.h"
#include "TransformMotion/TerBladePoseSampler.h"
#include "TerWeaponTrailComponent.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class USkeletalMeshComponent;
class UAnimNotifyState;
struct FAnimNotifyEventReference;

struct FTerWeaponTrailRequest
{
	TWeakObjectPtr<USkeletalMeshComponent> AnimationMesh;
	TWeakObjectPtr<UNiagaraComponent> Effect;
	TWeakObjectPtr<UAnimNotifyState> NotifyState;
	int32 NotifyInstanceId = INDEX_NONE;
	int32 MontageInstanceId = INDEX_NONE;

	/** Owned by this notify instance only; the attack trace keeps its own. */
	FTerBladePoseSampler Sampler;
	/** Mesh transform at the latest update. */
	FTransform LastMeshTransform = FTransform::Identity;
	/**
	 * This frame's samples, kept in mesh space. Notify ticks can run more than once per frame, the first before the
	 * character has moved; every update re-places them from the previous frame's transform to the current one.
	 */
	uint64 SampleFrame = 0;
	FTransform FrameStartMeshTransform = FTransform::Identity;
	float FrameRangeStart = 0.0f;
	TArray<FVector> FrameLocalBase;
	TArray<FVector> FrameLocalTip;
	TArray<float> FrameTimes;
	/** Last tip sent before this frame / in this frame's latest placement, for MinSampleSpacing. */
	FVector EmittedTip = FVector(TNumericLimits<double>::Max());
	FVector FrameEmittedTip = FVector(TNumericLimits<double>::Max());	FVector LastFallbackTip = FVector(TNumericLimits<double>::Max());
	/** The effect's system exposes the sample arrays; others are never written to (avoids missing-parameter logs). */
	bool bAcceptsSamples = false;
	bool bAcceptsSides = false;
};

/**
 * Socket-mounted origin; each notify owns a separate Niagara instance so old trails can finish.
 * Every update also writes the blade samples since the previous update to the system's User arrays
 * (BladeBaseSamples / BladeTipSamples as Position, BladeSampleAges as Float, oldest first). Systems that
 * spawn one ribbon particle per element get sub-frame curves; systems without those parameters ignore them.
 */
UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerWeaponTrailComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UTerWeaponTrailComponent();

	/** Use world-space particles, finite particle lifetimes and an inactive response that lets particles finish. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trail")
	TObjectPtr<UNiagaraSystem> TrailSystem;

	/** Evaluate the notify's source animation between frames. Off, or when the pose can't be sampled, one sample per update. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trail|Sampling")
	bool bSubframeSampling = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trail|Sampling",
		meta=(EditCondition="bSubframeSampling", ClampMin="30", ClampMax="1000", Units="Hz"))
	float SampleRate = 240.0f;

	/**
	 * Samples closer than this to the previous one are skipped (the notify's last sample is always kept). Small-scale
	 * wobble in the sampled path otherwise shows as bumps along the ribbon.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trail|Sampling",
		meta=(EditCondition="bSubframeSampling", ClampMin="0.0", Units="cm"))
	float MinSampleSpacing = 2.0f;
	/** Sockets on the mesh this component is attached to. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trail|Sampling")
	FName BaseSocketName = TEXT("Blade_Base");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Trail|Sampling")
	FName TipSocketName = TEXT("Blade_Tip");

	void BeginNotifyTrail(USkeletalMeshComponent* AnimationMesh, const FAnimNotifyEventReference& EventReference,
		UNiagaraSystem* OverrideSystem);
	/** NotifyState is the ticking notify itself; the event behind EventReference is not read on tick. */
	void UpdateNotifyTrail(USkeletalMeshComponent* AnimationMesh, const UAnimNotifyState* NotifyState,
		const FAnimNotifyEventReference& EventReference, float DeltaSeconds);
	void EndNotifyTrail(USkeletalMeshComponent* AnimationMesh, const UAnimNotifyState* NotifyState,
		const FAnimNotifyEventReference& EventReference);

	UFUNCTION(BlueprintCallable, Category="Ter|Trail")
	void StopTrails();

	/** Call after a discontinuous move. Old particles finish; active requests start new ribbons here. */
	UFUNCTION(BlueprintCallable, Category="Ter|Trail")
	void RestartTrails();

	static const FName BladeBaseSamplesParameter;
	static const FName BladeTipSamplesParameter;
	static const FName BladeSampleAgesParameter;
	/** Optional Vector array: normalized Tip - Base per sample, for CustomSideVector ribbons. */
	static const FName BladeSideSamplesParameter;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnUnregister() override;
	virtual void OnUpdateTransform(EUpdateTransformFlags UpdateTransformFlags, ETeleportType Teleport) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	UNiagaraComponent* SpawnTrail(UNiagaraSystem* System, USkeletalMeshComponent* AnimationMesh);
	static void FinishTrail(UNiagaraComponent* Effect);
	void OrderAgainstSampleWriters(UNiagaraComponent* Effect, USkeletalMeshComponent* AnimationMesh);
	FTerWeaponTrailRequest* FindRequest(const USkeletalMeshComponent* AnimationMesh, const UAnimNotifyState* NotifyState,
		const FAnimNotifyEventReference& EventReference);
	bool GetDisplayedBlade(FVector& OutBase, FVector& OutTip) const;
	void StartSampling(FTerWeaponTrailRequest& Request, const FAnimNotifyEventReference& EventReference);
	/**
	 * Fills the sample arrays from Request's frame samples, placed between the frame's start and MeshTransform,
	 * skipping samples within MinSampleSpacing of the previous one.
	 */
	void PlaceFrameSamples(FTerWeaponTrailRequest& Request, const FTransform& MeshTransform, float RangeEnd,
		float DeltaSeconds);
	static void BeginSampleFrame(FTerWeaponTrailRequest& Request);
	void WriteSamples(UNiagaraComponent* Effect, bool bWriteSides);
	static bool AcceptsSamples(const UNiagaraComponent* Effect);
	static bool HasUserParameter(const UNiagaraComponent* Effect, FName Name);

	TArray<FTerWeaponTrailRequest> Requests;
	bool bRestartingTrails = false;
	TArray<FVector> BaseSamples;
	TArray<FVector> TipSamples;
	TArray<float> SampleAges;
	TArray<FVector> SideSamples;
	/** Debug draw only: whether the arrays above came from the pose sampler (cyan) or the displayed-blade fallback (yellow). */
	bool bDebugSamplesFromPose = false;
	/** Effects whose arrays hold this frame's samples, with whether their side array needs clearing. */
	TMap<TWeakObjectPtr<UNiagaraComponent>, bool> PendingClear;
};
