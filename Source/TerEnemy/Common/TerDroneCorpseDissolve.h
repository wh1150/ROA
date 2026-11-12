#pragma once

#include "CoreMinimal.h"
#include "SceneTypes.h"
#include "TerDroneCorpseDissolve.generated.h"

class UMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

USTRUCT()
struct FTerDroneCorpseDissolveMesh
{
	GENERATED_BODY()
	UPROPERTY() TWeakObjectPtr<UMeshComponent> Mesh;
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Materials;
	/** Global progress at which this piece's own (jittered) dissolve completes. */
	float EndProgress = 1.0f;
	EShadowCacheInvalidationBehavior ShadowBehavior = EShadowCacheInvalidationBehavior::Auto;
	bool bHidden = false;
};

USTRUCT()
struct FTerDroneCorpseDissolveMaterial
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UMaterialInterface> Original;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Dissolving;
};

/** Preserves each original surface and restores pooled drones' materials. */
USTRUCT()
struct TERENEMY_API FTerDroneCorpseDissolve
{
	GENERATED_BODY()
	/** Original surface to dissolve-capable variant, authored by the owning Blueprint. */
	UPROPERTY(EditAnywhere, Category="Materials")
	TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInterface>> Replacements;
	static constexpr float StartTimeJitter = 1.0f;
	static constexpr float MinDurationScale = 0.7f;
	static constexpr float MaxDurationScale = 1.3f;
	/** Reserved corpse CPD slots; all material slots on a piece share the same timing. */
	static constexpr int32 StartOffsetDataIndex = 26;
	static constexpr int32 DurationRateDataIndex = 27;
	static float GetEndDelay(float Duration) { return Duration > 0.0f ? StartTimeJitter + Duration * (MaxDurationScale - 1.0f) : 0.0f; }
	void Begin(UObject* Owner, UMaterialInterface* Parent, TConstArrayView<UMeshComponent*> Meshes, float Duration = 1.0f);
	void Update(float Progress);
	void Reset();
	bool IsActive() const { return !Targets.IsEmpty(); }

private:
	UPROPERTY(Transient) TArray<FTerDroneCorpseDissolveMaterial> Materials;
	UPROPERTY(Transient) TArray<FTerDroneCorpseDissolveMesh> Targets;
};
