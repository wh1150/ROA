#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerSlumRoadWidthVolume.generated.h"

class UBoxComponent;

/**
 * Overrides the slum road width (Ter Slum Corridor node) where road centerlines pass through this box's XY footprint.
 * Affects house setback, road/fence clearance and the landscape road groove width.
 * Edits are not applied live: they only mark the corridor PCG components dirty, so the next Generate press rebuilds them.
 */
UCLASS()
class TERGAME_API ATerSlumRoadWidthVolume : public AActor
{
	GENERATED_BODY()
public:
	ATerSlumRoadWidthVolume();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Road Width")
	TObjectPtr<UBoxComponent> Box;

	/** Road width inside the box (replaces the node's RoadWidth). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Road Width", meta = (ClampMin = "100", Units = "cm"))
	double RoadWidth = 1400;

	/** Distance outside the box over which the width blends back to the node's RoadWidth. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Road Width", meta = (ClampMin = "0", Units = "cm"))
	double BlendDistance = 500;

	/** Where volumes overlap, the highest priority wins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Road Width")
	int32 Priority = 0;

	/** Force-regenerate every PCG component in the level whose graph has a Ter Slum Corridor node. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Road Width")
	void RegenerateCorridors();

	/** 1 inside the XY footprint, fading to 0 over BlendDistance outside it. */
	double GetWeight(const FVector2D& Point) const;

#if WITH_EDITOR
	virtual void PostEditMove(bool bFinished) override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditUndo() override;
	virtual void Destroyed() override;
private:
	/** Marks the corridor PCG components dirty without generating, so a plain Generate rebuilds them (PCG does not track volumes). */
	void MarkCorridorsDirty() const;
#endif
};

namespace TerSlumRoadWidth
{
	/** The width volumes of a world, gathered once per generation. */
	struct TERGAME_API FField
	{
		TArray<const ATerSlumRoadWidthVolume*> Volumes;

		void Gather(const UWorld* World);
		bool IsEmpty() const { return Volumes.IsEmpty(); }
		/** Road width at a centerline point: the strongest-priority volume blended over Default. */
		double Width(const FVector2D& Point, double Default) const;
	};
}
