#pragma once

#include "GameFramework/Actor.h"
#include "Engine/HitResult.h"
#include "TerSwordWaveActor.generated.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
struct FCollisionQueryParams;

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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave", meta=(ClampMin="1.0", Units="cm/s"))
	float Speed = 3000.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave", meta=(ClampMin="1.0", Units="cm"))
	float Distance = 1300.0f;

	/** Full dimensions in cm. The mesh and enemy hit box use the same size. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave", meta=(ClampMin="1.0", Units="cm"))
	FVector Size = FVector(120.0, 360.0, 24.0);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave", meta=(DisplayName="Mesh"))
	TObjectPtr<UStaticMesh> WaveMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave")
	TObjectPtr<UMaterialInterface> Material;

	/** No material disables surface scars, including their contact queries. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar")
	TObjectPtr<UMaterialInterface> ScarMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar", meta=(ClampMin="1.0", Units="cm"))
	float ScarWidth = 80.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar", meta=(ClampMin="10.0", Units="cm"))
	float ScarSampleDistance = 40.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Sword Wave|Scar", meta=(ClampMin="0.01", Units="s"))
	float ScarLifetime = 0.5f;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void MoveAndHit(float Step);
	void LeaveScars(const FVector& Start, float Step, const FCollisionQueryParams& Query);
	void SampleScarContacts(const FVector& Center, const FCollisionQueryParams& Query);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mesh;

	TSet<TWeakObjectPtr<AActor>> HitActors;
	TArray<FHitResult> QueryHits;
	TArray<FHitResult> ScarQueryHits;
	FHitResult ScarContacts[6];
	float DistanceToScarSample = 0.0f;
	FVector TravelDirection = FVector::ForwardVector;
	FVector HalfSize = FVector::OneVector;
	float Travelled = 0.0f;
	float StopDistance = 0.0f;
	bool bHitWall = false;
};
