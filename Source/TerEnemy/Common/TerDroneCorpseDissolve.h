#pragma once

#include "CoreMinimal.h"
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
	/** Called by the owning UObject constructor to preload the corpse-only material variants. */
	void InitializeMaterials();
	static constexpr float StartTimeJitter = 0.3f;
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
	UPROPERTY() TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInterface>> Replacements;
	UPROPERTY(Transient) TArray<FTerDroneCorpseDissolveMaterial> Materials;
	UPROPERTY(Transient) TArray<FTerDroneCorpseDissolveMesh> Targets;
};
