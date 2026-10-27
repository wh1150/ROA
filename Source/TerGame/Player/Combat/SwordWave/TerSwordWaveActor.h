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
struct FCollisionQueryParams;

struct FTerSwordWaveScar
{
	TWeakObjectPtr<UDecalComponent> Decal;
	TWeakObjectPtr<UMaterialInstanceDynamic> Material;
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
	void Initialize(const FVector& Direction);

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

	/** No material disables surface scars, including their contact queries. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar")
	TObjectPtr<UMaterialInterface> ScarMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar", meta=(ClampMin="1.0", Units="cm"))
	float ScarWidth = 80.0f;

	/** Length multiplier along surface travel. Frontal blade-span scars keep their original length. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar", meta=(ClampMin="0.01"))
	float ScarLengthScale = 10.0f;

	/** Seconds to keep the painted scar before erasing begins. Does not change erase speed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar", meta=(ClampMin="0.0", Units="s"))
	float ScarFadeDelay = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar", meta=(ClampMin="10.0", Units="cm"))
	float ScarSampleDistance = 40.0f;

	/** Distance along a continuous surface contact between decal spawns. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar", meta=(ClampMin="10.0", Units="cm"))
	float ScarSpawnDistance = 200.0f;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void MoveAndHit(float Step);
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
	float DistanceToScarSample = 0.0f;
	FVector TravelDirection = FVector::ForwardVector;
	FVector HalfSize = FVector::OneVector;
	float Travelled = 0.0f;
	float StopDistance = 0.0f;
	bool bHitWall = false;
};
