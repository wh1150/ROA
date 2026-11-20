#pragma once

#include "Components/ActorComponent.h"
#include "World/Event/TerTransitionDitherComponent.h"
#include "TerSpawnAppearanceComponent.generated.h"

/** Owns the temporary slots and overlays for one enemy's appearance. */
UCLASS(Transient)
class TERGAME_API UTerSpawnAppearanceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerSpawnAppearanceComponent();

	static constexpr int32 StartTimeDataIndex = 28;
	static constexpr int32 DurationDataIndex = 29;
	static constexpr int32 DirectionDataIndex = 30;

	static UTerSpawnAppearanceComponent* BeginDissolve(
		AActor* Target, UMaterialInterface* Material, float Duration,
		float RevealDuration, FSimpleDelegate OnFinished);

	static UTerSpawnAppearanceComponent* BeginOverlay(
		AActor* Target, UMaterialInterface* OverlayMaterial, float Duration, FSimpleDelegate OnFinished);

protected:
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
	static UTerSpawnAppearanceComponent* Create(
		AActor* Target, UMaterialInterface* Material, FSimpleDelegate OnFinished);
	void GatherMeshes();
	void SetTiming(float Duration, bool bAppear);
	void ApplyOverlay();
	void FinishDissolveStage();
	void Finish();
	void RestoreSlots();
	void RestoreOverlays();

	UPROPERTY(Transient)
	TArray<FTerTransitionDitherSlot> Slots;

	/** Index is unused for per-mesh overlays. */
	UPROPERTY(Transient)
	TArray<FTerTransitionDitherSlot> Overlays;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> EffectMaterial;

	TArray<TWeakObjectPtr<UMeshComponent>> Meshes;
	FTimerHandle PhaseTimer;
	FSimpleDelegate Finished;
	float RevealDurationSeconds = 0.0f;
};
