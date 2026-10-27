#pragma once

#include "GameFramework/Actor.h"
#include "Engine/HitResult.h"
#include "TerSwordWaveActor.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UDecalComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UTerSwordWaveScarDefinition;
struct FCollisionQueryParams;

struct FTerSwordWaveScar
{
	TWeakObjectPtr<UDecalComponent> Decal;
	TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	TWeakObjectPtr<UNiagaraComponent> Effects;
	FVector Start;
	FVector Direction;
	float Length = 0.0f;
	float Progress = 0.0f;
	int32 ContactIndex = 0;
};

/** A local, notify-spawned test projectile, following the existing single-player combat path. */
UCLASS(Blueprintable)
class TERGAME_API ATerSwordWaveActor : public AActor
{
	GENERATED_BODY()

public:
	ATerSwordWaveActor();
	void Initialize(const FVector& Direction, bool bInLeaveScars);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave", meta=(ClampMin="0.0"))
	float Damage = 35.0f;

	/** 검기가 맞혔을 때 히트스톱을 요청할지입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave")
	bool bHitStop = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave", meta=(ClampMin="1.0", Units="cm/s"))
	float Speed = 3000.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave", meta=(ClampMin="1.0", Units="cm"))
	float Distance = 1300.0f;

	/** Full dimensions in cm. Scales the visual and sizes the enemy hit box. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave", meta=(ClampMin="1.0", Units="cm"))
	FVector Size = FVector(120.0, 360.0, 24.0);

	/** Niagara visual attached to the projectile. When set, the mesh is hidden. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave")
	TObjectPtr<UNiagaraSystem> WaveEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave", meta=(DisplayName="Mesh"))
	TObjectPtr<UStaticMesh> WaveMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave")
	TObjectPtr<UMaterialInterface> Material;

	/** Selects the scar's appearance and sizing; the montage notify enables painting. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar", meta=(BlueprintBaseOnly))
	TSubclassOf<UTerSwordWaveScarDefinition> ScarClass;

	/** Scars painted per surface contact over the whole flight; 0 = unlimited. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar", meta=(ClampMin="0"))
	int32 ScarMaxCount = 0;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	// Hidden legacy defaults remain readable until the existing BP is assigned a scar definition.
	// Initialize also uses these fields as the wave's immutable resolved scar settings.
	UPROPERTY()
	TObjectPtr<UMaterialInterface> ScarMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> ScarEffect;
	UPROPERTY()
	float ScarWidth = 80.0f;
	UPROPERTY()
	float ScarLengthScale = 10.0f;
	UPROPERTY()
	float ScarFadeDelay = 0.0f;
	UPROPERTY()
	float ScarSampleDistance = 40.0f;
	UPROPERTY()
	float ScarSpawnDistance = 200.0f;

	void MoveAndHit(float Step);
	void FinishTravel();
	void LeaveScars(const FVector& Start, float Step, const FCollisionQueryParams& Query);
	void SampleScarContacts(const FVector& Center, float SampleTime, const FCollisionQueryParams& Query);
	void UpdateScarProgress(int32 ContactIndex, const FVector* ContactPoint);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UNiagaraComponent> Niagara;

	TSet<TWeakObjectPtr<AActor>> HitActors;
	TArray<FHitResult> QueryHits;
	TArray<FHitResult> ScarQueryHits;
	TArray<FTerSwordWaveScar> DrawingScars;
	FHitResult ScarContacts[6];
	float ScarDistanceSinceSpawn[6] = {};
	int32 ScarSpawnCount[6] = {};
	float DistanceToScarSample = 0.0f;
	FVector TravelDirection = FVector::ForwardVector;
	FVector HalfSize = FVector::OneVector;
	float Travelled = 0.0f;
	float StopDistance = 0.0f;
	bool bHitWall = false;
	bool bLeaveScars = false;
};
