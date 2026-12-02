// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Containers/Ticker.h"
#include "TerCutoutComponent.generated.h"

class UPrimitiveComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

UENUM(BlueprintType)
enum class ETerCutoutShape : uint8
{
	/** Not a shape: a slot holding 0 is free. */
	None = 0 UMETA(Hidden),
	/** Ellipsoid: Extent is the radius on each axis. */
	Sphere = 1,
	/** Box: Extent is the half size on each axis. */
	Box = 2,
	/** Any closed static mesh (Cutter Mesh), baked once into the shape atlas. Its bounds give the size. */
	Mesh = 3,
};

/**
 * Hides the part of static meshes that lies inside its shape, like a decal that removes surface instead of painting it.
 *
 * In the editor it finds the static mesh components its shape overlaps, writes its shape into one of their two
 * custom primitive data cutout slots (0..11 or 12..23), and swaps their cutout-capable materials to a Masked variant
 * (Project Settings > Ter Decal > Cutout). MF_TerCutout in the material does the per-pixel cut.
 * Meshes it no longer overlaps get their slot cleared and their original materials back.
 * Added inside a Blueprint, it applies itself in the editor whenever the construction script runs (no Apply button there).
 *
 * Visual only: collision is unchanged.
 */
UCLASS(ClassGroup = (Ter), meta = (BlueprintSpawnableComponent, DisplayName = "Ter Cutout"))
class TERGAME_API UTerCutoutComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UTerCutoutComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cutout")
	ETerCutoutShape Shape = ETerCutoutShape::Sphere;

	/** Radius (Sphere) or half size (Box) per axis, before the component scale. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cutout", meta = (ClampMin = "0.1", EditCondition = "Shape != ETerCutoutShape::Mesh", EditConditionHides))
	FVector Extent = FVector(50.0);

	/** Closed mesh whose volume is cut away; scale the component to resize it. Baked once per mesh (Project Settings > Ter Decal). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cutout", meta = (EditCondition = "Shape == ETerCutoutShape::Mesh", EditConditionHides))
	TObjectPtr<UStaticMesh> CutterMesh;

	/**
	 * Shrinks the hole by this many centimetres all around, so its edge stays inside the fill and no gap shows through.
	 * The hole of a baked mesh is a low-resolution approximation of the mesh, so it needs roughly one voxel of inset.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cutout", meta = (ClampMin = "0.0", UIMax = "20.0", Units = "cm"))
	float HoleInset = 2.0f;

	/** World-space centre of the shape (the mesh bounds centre for Mesh). */
	FVector GetShapeCenter() const;

	/** Only cut static meshes of the actor this component belongs to (for cutouts placed inside a house Blueprint). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cutout")
	bool bOnlyOwnerComponents = false;

	/**
	 * Meshes carrying this tag are never cut: put it in a static mesh component's Component Tags, or in an actor's
	 * Tags to protect all of its meshes. A mesh tagged after it was cut is released on the next apply.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cutout")
	FName ExcludeTag = TEXT("NoCutout");

	/**
	 * Fill the cut: draws the inside of the shape wherever it lies within a cut mesh's box, so a hole through a wall
	 * shows the wall's thickness. Exact for slab- and box-like meshes; other shapes are approximated by their bounds.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cutout|Fill")
	bool bFillCut = true;

	/** Material for the fill (an MM_TerCutoutCap instance). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cutout|Fill", meta = (EditCondition = "bFillCut"))
	TObjectPtr<UMaterialInterface> CapMaterial;

	/** Recreates the fill meshes from the meshes this cutout currently holds a slot in. */
	UFUNCTION(BlueprintCallable, Category = "Cutout")
	void RebuildCaps();

	/** Writes the cutout into every overlapping mesh and releases meshes it left. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Cutout")
	void ApplyCutout();

	/** Removes this cutout from every mesh it was applied to. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Cutout")
	void ClearCutout();

	/** World-space extent of the shape (Extent times the component scale). */
	FVector GetScaledExtent() const;

	/** World-space box enclosing the shape. */
	FBox GetWorldBounds() const;

	int32 GetCutoutId() const { return CutoutId; }

	/** Number of custom primitive data floats one cutout uses, and how many cutouts a mesh can hold. */
	static constexpr int32 FloatsPerCutout = 12;
	static constexpr int32 SlotsPerMesh = 2;
	/** Hole inset (cm) of slot N is stored at InsetDataIndex + N, after both slots. */
	static constexpr int32 InsetDataIndex = FloatsPerCutout * SlotsPerMesh;

	//~ UObject / UActorComponent
	virtual void PostInitProperties() override;
	virtual void PostDuplicate(bool bDuplicateForPIE) override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
	/** Identifies this cutout inside a mesh's custom primitive data, so slots can be found and released. */
	UPROPERTY(VisibleAnywhere, AdvancedDisplay, Category = "Cutout")
	int32 CutoutId = 0;

	/** World box of the last apply, so meshes the cutout moved away from can be found and released. */
	UPROPERTY()
	FBox LastAppliedBounds = FBox(ForceInit);

	/** Fill meshes, one per cut mesh. Created at runtime and in the editor, never saved. */
	UPROPERTY(Transient, DuplicateTransient)
	TArray<TObjectPtr<UStaticMeshComponent>> Caps;

	/** Meshes drawn for the fill of the analytic shapes (unit sphere radius 50, unit cube half size 50). */
	UPROPERTY()
	TObjectPtr<UStaticMesh> CapSphereMesh;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CapBoxMesh;

	/** Fill mesh of Cutter Mesh: the surface of its baked field, so it meets the hole edge. Set on apply. */
	UPROPERTY()
	TObjectPtr<UStaticMesh> ShapeCapMesh;

	FTSTicker::FDelegateHandle PendingCapRebuild;

	/** The next scheduled update re-applies the cutout instead of only rebuilding the fill (Blueprint components). */
	bool bPendingApply = false;

	void DestroyCaps();
	void ScheduleCapRebuild();
	void UpdateTargets(bool bClearOnly);
	void WriteSlot(UPrimitiveComponent* Target, int32 Slot) const;
	static void ClearSlot(UPrimitiveComponent* Target, int32 Slot);
	int32 FindOwnSlot(const UPrimitiveComponent* Target) const;
	static int32 FindFreeSlot(const UPrimitiveComponent* Target);
	static bool HasAnyCutout(const UPrimitiveComponent* Target);
	bool IsExcluded(const UPrimitiveComponent* Target) const;
	static void SwapToCutoutMaterials(UPrimitiveComponent* Target);
	static void RestoreMaterials(UPrimitiveComponent* Target);
	/** Turns off Affect Distance Field Lighting on a cut mesh (the distance field cannot show the cut). */
	static void DisableDistanceField(UPrimitiveComponent* Target);
	/** Turns it back on when the last cutout leaves the mesh, if DisableDistanceField turned it off. */
	static void RestoreDistanceField(UPrimitiveComponent* Target);
	void AssignNewId();
};
