#pragma once

#include "Components/ActorComponent.h"
#include "TerWeaponScarComponent.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class UNiagaraSystem;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class USceneComponent;
class UTerAttackTraceComponent;
struct FHitResult;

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
	TObjectPtr<UProceduralMeshComponent> Mesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FVector2D> BirthTimes;
	TArray<FTerWeaponScarPoint> Points;
	TArray<FTerWeaponScarPoint> RenderPoints;
	TArray<float> RenderWidths;
	int32 RenderedControlCount = 0;
	TWeakObjectPtr<UPrimitiveComponent> Surface;
	FVector LeadingDirection = FVector::ZeroVector;
	FVector LeadingSide = FVector::ZeroVector;
	FVector TrailingSide = FVector::ZeroVector;
	double StartTime = 0.0;
	double LastPointTime = 0.0;
	bool bTaperStart = true;
	bool bTaperEnd = true;
	bool bActive = false;
	bool bDirty = false;
};

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerWeaponScarComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerWeaponScarComponent();
	void SetAttackTrace(UTerAttackTraceComponent* InAttackTrace);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Scar")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar")
	TObjectPtr<UMaterialInterface> ScarMaterial;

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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(Units="cm"))
	float RayOriginHeightOffset = 30.0f;

	// Minimum pose count, including the previous and current ray endpoints.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="2", ClampMax="8"))
	int32 BladeSamplesPerUpdate = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="1.0", Units="cm"))
	float MaxBladeSampleTravel = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar", meta=(ClampMin="1", ClampMax="32"))
	int32 MaxBladeSubsteps = 16;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar|Pool", meta=(ClampMin="1", ClampMax="32"))
	int32 MaxScars = 8;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scar|Pool", meta=(ClampMin="4", ClampMax="256"))
	int32 MaxPointsPerScar = 96;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleAttackStarted(const FVector& Base, const FVector& Tip);
	void HandleAttackEnded();
	void SampleBlade();
	void ProcessBladeFrame(const FVector& RayStart, const FVector& Tip, double Time, bool bStarting = false);
	bool ProjectContact(UPrimitiveComponent* Surface, const FVector& Position, const FVector& Normal,
		FHitResult& Hit) const;
	void FinishContact();
	void AppendContact(const FHitResult& Hit, double PointTime);
	void AddStripPoint(const FTerWeaponScarPoint& Point);
	int32 AcquireStrip(const FVector& Position, double PointTime);
	void RebuildStrip(FTerWeaponScarStrip& Strip);
	void FlushMeshes();
	FVector ProjectEdge(UPrimitiveComponent* Surface, const FVector& Position, const FVector& Normal) const;
	void UpdateSparks(const FHitResult& Hit);

	UPROPERTY(Transient)
	TArray<FTerWeaponScarStrip> Strips;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Sparks;

	TWeakObjectPtr<UTerAttackTraceComponent> AttackTrace;
	TWeakObjectPtr<USceneComponent> WeaponMesh;
	TWeakObjectPtr<UPrimitiveComponent> CurrentSurface;
	FTerWeaponScarPoint LastContact;
	TArray<FTerWeaponScarPoint> PendingPoints;
	double PendingLength = 0.0;
	FVector LastDirection = FVector::ZeroVector;
	FVector LocalTip = FVector::ZeroVector;
	FVector PreviousRayStart = FVector::ZeroVector;
	FVector PreviousTip = FVector::ZeroVector;
	double PreviousSampleTime = 0.0;
	bool bAttackActive = false;
	bool bPendingAttackEnd = false;
	bool bHasContact = false;
	int32 CurrentStrip = INDEX_NONE;
};
