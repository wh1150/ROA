// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Debug/DebugDrawComponent.h"
#include "TerShantyDebugDraw.generated.h"

/** What Ter Shanty Clusters draws in the viewport (bit flags, combine by adding). */
UENUM(BlueprintType, meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class ETerShantyDebug : uint8
{
	None = 0,
	Mask = 1 << 0,        // usable area outline (green) and masked areas: road (grey), detail zone (red), manual houses (orange)
	Centers = 1 << 1,     // cluster centres
	Blocks = 1 << 2,      // block polygons (blue = reachable, magenta = no access)
	Alleys = 1 << 3,      // alley centre cells (yellow = connected to a road, red = isolated) and junctions
	Ids = 1 << 4,         // cluster / area ids and stats as text
	Parcels = 1 << 5,     // (phase 2)
	Houses = 1 << 6,      // (phase 2)
	Fences = 1 << 7,      // (phase 3)
};
ENUM_CLASS_FLAGS(ETerShantyDebug);

/**
 * Editor-only line / text overlay for the shanty layout. Lives on the zone actor, is transient (never saved) and is
 * rewritten by the Ter Shanty Clusters node on every generation, so stale overlays cannot pile up.
 */
UCLASS(ClassGroup = (Ter), Transient, meta = (BlueprintSpawnableComponent))
class TERGAME_API UTerShantyDebugDrawComponent : public UDebugDrawComponent
{
	GENERATED_BODY()
public:
	UTerShantyDebugDrawComponent();

	struct FLine { FVector A, B; FColor Color; float Thickness = 0.f; };
	struct FText { FString Text; FVector Location; FColor Color; };

	/** Replace the overlay. Game thread only. */
	void SetOverlay(TArray<FLine>&& InLines, TArray<FText>&& InTexts);
	void ClearOverlay();

	/** Find or create the overlay component on this actor (editor worlds only; returns null in game worlds). */
	static UTerShantyDebugDrawComponent* FindOrCreate(AActor* Owner);

protected:
	virtual FDebugRenderSceneProxy* CreateDebugSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

private:
	TArray<FLine> Lines;
	TArray<FText> Texts;
	FBox OverlayBounds = FBox(ForceInit);
};
