#pragma once

#include "Components/ActorComponent.h"
#include "Engine/HitResult.h"
#include "TerWeaponScarComponent.generated.h"

class UMaterialInterface;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class UNiagaraSystem;
class UPrimitiveComponent;
class UTerPlayerAttackComponent;
class UTerAnimNotifyState_PlayerWeaponScar;
class USkeletalMeshComponent;
class USceneComponent;
struct FAnimNotifyEventReference;
struct FHitResult;
struct FCollisionQueryParams;

struct FTerWeaponScarPoint
{
	FVector Position = FVector::ZeroVector;
	FVector Normal = FVector::UpVector;
	double Time = 0.0;
};

USTRUCT()
struct FTerWeaponScarStrip
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UDecalComponent> Decal;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	TArray<FTerWeaponScarPoint> Points;
	TWeakObjectPtr<UPrimitiveComponent> Surface;
	FName BoneName = NAME_None;
	double StartTime = 0.0;
	double LastPointTime = 0.0;
	bool bActive = false;
	bool bDirty = false;
	bool bUsesShaderTime = false;
	bool bDirectionalAttack = false;
	int32 ReceiverStencil = 0;
	float Lifetime = 3.0f;
	float FadeDuration = 1.0f;
	float LastFade = 1.0f;
};

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerWeaponScarComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerWeaponScarComponent();
	void SetAttackTrace(UTerPlayerAttackComponent* InAttackTrace);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// One drawing stream per weapon. A new stream replaces the old one; existing decals keep fading.
	UFUNCTION(BlueprintCallable, Category="Scar")
	int32 BeginScar(UMaterialInterface* Material = nullptr);

	// World-space contact ray. External callers provide their own endpoints without attack tip extension.
	UFUNCTION(BlueprintCallable, Category="Scar")
	void UpdateScar(int32 Handle, const FVector& RayStart, const FVector& RayEnd);

	UFUNCTION(BlueprintCallable, Category="Scar")
	void EndScar(int32 Handle);

	// Notify state bookkeeping stays on the weapon instance, never on the shared notify asset.
	void BeginNotifyScar(UTerAnimNotifyState_PlayerWeaponScar* Source, USkeletalMeshComponent* Mesh,
		USceneComponent* WeaponMesh, const FAnimNotifyEventReference& EventReference);
	void UpdateNotifyScar(const UTerAnimNotifyState_PlayerWeaponScar* Source, const FAnimNotifyEventReference& EventReference);
	void EndNotifyScar(const UTerAnimNotifyState_PlayerWeaponScar* Source, const FAnimNotifyEventReference& EventReference);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Scar")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar|Decal")
	TObjectPtr<UMaterialInterface> DecalMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar|Decal", meta=(ClampMin="0.1", Units="cm"))
	float DecalProjectionDepth = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar|Decal", meta=(ClampMin="0.1", Units="cm"))
	float MonsterDecalProjectionDepth = 96.0f;

	// Only direction-corrected scars filter static receivers; two mesh dimensions must reach this size.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar|Attack Surface", meta=(ClampMin="1.0", Units="cm"))
	float MinWallDimension = 100.0f;

	// Use a looping system with world-space particles; local +Z faces away from the surface.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar")
	TObjectPtr<UNiagaraSystem> SparkSystem;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="0.1", Units="cm"))
	float Width = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="0.1"))
	float Lifetime = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="0.01"))
	float FadeDuration = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="0.1"))
	float SampleDistance = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="0.0", Units="cm"))
	float MinScarLength = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="1.0", ClampMax="180.0", Units="deg"))
	float MaxTurnAngle = 70.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="1.0"))
	float MaxConnectionDistance = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="0.0"))
	float SurfaceOffset = 0.15f;

	// Character-based origin used by the dedicated Weapon Scar notify state.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(Units="cm"))
	float RayOriginHeightOffset = 30.0f;

	// Extends only the scar ray beyond the sampled tip (including the attack notify's TipOffset).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="0.0", Units="cm"))
	float TipExtension = 60.0f;

	// Notify/external minimum pose count, including both endpoints. Dense attack poses use spatial travel only.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="2", ClampMax="8"))
	int32 BladeSamplesPerUpdate = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="1.0", Units="cm"))
	float MaxBladeSampleTravel = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="1", ClampMax="32"))
	int32 MaxBladeSubsteps = 16;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar|Pool", meta=(ClampMin="1", ClampMax="32"))
	int32 MaxScars = 20;

	// Preserve the previous contact-point capacity for existing Blueprint settings.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar|Pool", meta=(ClampMin="4", ClampMax="256"))
	int32 MaxPointsPerScar = 96;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleAttackStarted(const FVector& Base, const FVector& Tip);
	void HandleBladeSampled(const FVector& Base, const FVector& Tip);
	void HandleAttackEnded();
	bool MatchesScarNotify(const UTerAnimNotifyState_PlayerWeaponScar* Source, const FAnimNotifyEventReference& EventReference) const;
	void SampleNotifyScar();
	void ClearNotifyScar();
	void UpdateScarSample(int32 Handle, const FVector& RayStart, const FVector& RayEnd, bool bDensePoseSample);
	void ProcessBladeFrame(const FVector& RayStart, const FVector& Tip, double Time, bool bStarting, bool bDensePoseSample);
	bool IsAttackWallReceiver(const FHitResult& Hit) const;
	bool FindAttackWallContact(const FVector& Start, const FVector& End, const FCollisionQueryParams& Params,
		FHitResult& OutHit, float& OutOcclusionTime);
	bool FindMonsterContact(const FVector& Start, const FVector& End, const FCollisionQueryParams& Params,
		float MaxTime, FHitResult& OutHit);
	FTransform GetSurfaceTransform(UPrimitiveComponent* Surface, FName BoneName) const;
	bool ProjectContact(UPrimitiveComponent* Surface, const FVector& Position, const FVector& Normal,
		FHitResult& Hit) const;
	void FinishContact();
	void ResetAttackScarDirection();
	// Attack scars always use direction correction; Weapon Scar notifies opt in with bDirectionCorrection.
	bool IsDirectionalScarActive() const { return ActiveScarHandle != INDEX_NONE && bDirectionalScar; }
	bool AppendContact(const FHitResult& Hit, double PointTime);
	bool AppendAttackContact(const FHitResult& Hit, double PointTime);
	void AddStripPoint(const FTerWeaponScarPoint& Point);
	int32 AcquireStrip(const FVector& Position, double PointTime);
	void SetStripMaterial(FTerWeaponScarStrip& Strip, UMaterialInterface* Material);
	void RebuildDecal(FTerWeaponScarStrip& Strip);
	void UpdateSparks(const FHitResult& Hit);

	UPROPERTY(Transient)
	TArray<FTerWeaponScarStrip> Strips;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Sparks;

	// In addition to the strip pool, retain at most MaxScars spare MIDs for switching attack MIs.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> CachedMaterials;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ActiveScarMaterial;

	TWeakObjectPtr<UTerPlayerAttackComponent> AttackTrace;
	TWeakObjectPtr<UTerAnimNotifyState_PlayerWeaponScar> ScarNotifySource;
	TWeakObjectPtr<USkeletalMeshComponent> ScarNotifyMesh;
	TWeakObjectPtr<USceneComponent> ScarNotifyWeaponMesh;
	int32 ScarNotifyInstanceId = INDEX_NONE;
	int32 ScarNotifyMontageId = INDEX_NONE;
	int32 NotifyScarHandle = INDEX_NONE;
	TWeakObjectPtr<UPrimitiveComponent> CurrentSurface;
	FName CurrentBoneName = NAME_None;
	FTerWeaponScarPoint LastContact;
	FTerWeaponScarPoint AttackScarStart;
	FVector AttackScarDirection = FVector::ZeroVector;
	FVector AttackScarSampleOffset = FVector::ZeroVector;
	FVector AttackScarSampleDirection = FVector::ZeroVector;
	TWeakObjectPtr<UPrimitiveComponent> AttackScarSurface;
	FName AttackScarBoneName = NAME_None;
	double AttackScarProgress = 0.0;
	double AttackScarPathLength = 0.0;
	double AttackScarForwardProgress = 0.0;
	bool bHasAttackScarStart = false;
	TArray<FTerWeaponScarPoint> PendingPoints;
	TArray<FHitResult> MonsterQueryHits;
	TArray<FHitResult> WallQueryHits;
	double PendingLength = 0.0;
	FVector LastDirection = FVector::ZeroVector;
	FVector PreviousRayStart = FVector::ZeroVector;
	FVector PreviousTip = FVector::ZeroVector;
	double PreviousSampleTime = 0.0;
	float ActiveLifetime = 3.0f;
	float ActiveFadeDuration = 1.0f;
	int32 LastScarHandle = 0;
	int32 ActiveScarHandle = INDEX_NONE;
	int32 AttackScarHandle = INDEX_NONE;
	bool bHasBladeSample = false;
	bool bDirectionalScar = false;
	bool bHasContact = false;
	int32 CurrentStrip = INDEX_NONE;
};
