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
 * Visual only unless Cut Collision is on: then cut meshes get collision that matches the hole (see TerCutoutCollision).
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

	/**
	 * Cut the collision too, so characters and traces pass through the hole. Each cut mesh gets a generated collision
	 * mesh (its LOD0 minus the shape) on a hidden component, and its own collision is turned off until the cut is
	 * released. Not for instanced meshes. Generated in the editor (Cutout Variant Folder/Collision).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cutout|Collision")
	bool bCutCollision = false;

	/** Draws the cutout shape as wireframe lines in the editor and PIE (not in Shipping). Mesh shapes draw every edge of the Cutter Mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cutout|Debug")
	bool bShowDebugShape = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cutout|Debug", meta = (EditCondition = "bShowDebugShape"))
	FColor DebugShapeColor = FColor::Orange;

	/** Turns the debug drawing on or off at runtime. */
	UFUNCTION(BlueprintCallable, Category = "Cutout|Debug")
	void SetShowDebugShape(bool bShow);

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
	/** 1 at CollisionDataIndex + N when the cutout in slot N cuts collision. */
	static constexpr int32 CollisionDataIndex = InsetDataIndex + SlotsPerMesh;
	/** 1 at SameActorDataIndex + N when the cutout in slot N belongs to the cut mesh's own actor (see ReleaseOrphanSlots). */
	static constexpr int32 SameActorDataIndex = CollisionDataIndex + SlotsPerMesh;
	/**
	 * Path hash of the actor whose cutout wrote slot N, in two 23-bit halves at WriterActorDataIndex + N (low) and
	 * WriterActorDataIndex + SlotsPerMesh + N (high). 0 in slots written before it was recorded.
	 */
	static constexpr int32 WriterActorDataIndex = SameActorDataIndex + SlotsPerMesh;
	/** Stable key of the cutout that wrote slot N (its actor and SCS node; its id changes with its settings). */
	static constexpr int32 WriterKeyDataIndex = WriterActorDataIndex + SlotsPerMesh * 2;
	static_assert(WriterKeyDataIndex + SlotsPerMesh <= 36, "Custom primitive data holds 36 floats.");

	/**
	 * Clears the slots of Actor's meshes that its own cutouts wrote and that no cutout of Actor holds any more (the cutout
	 * was removed from the Blueprint). The construction script carries a mesh's custom data and materials over, so
	 * without this the old hole stayed until the actor was placed again. With Writers (the world's actors, loaded or not),
	 * slots another actor's cutout wrote are cleared too when that actor is gone, or is loaded and none of its cutouts
	 * holds the slot. Runs on its own after a Blueprint compile and when actors load in the editor. Returns the number of
	 * slots cleared.
	 */
	static int32 ReleaseOrphanSlots(AActor* Actor, const struct FTerCutoutWriterIndex* Writers = nullptr);

	/**
	 * Clears every slot in World whose cutout id belongs to no loaded cutout, on any actor (console: Ter.Cutout.CleanOrphans).
	 * Cuts made by cutouts in unloaded World Partition cells are cleared too: load them first. Skips HLOD actors.
	 */
	static int32 ReleaseAllOrphanSlots(UWorld* World);

	//~ UObject / UActorComponent
	virtual void PostInitProperties() override;
	virtual void PostDuplicate(bool bDuplicateForPIE) override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual void PostEditComponentMove(bool bFinished) override;
#endif

private:
	/** Identifies this cutout inside a mesh's custom primitive data, so slots can be found and released. */
	UPROPERTY(VisibleAnywhere, AdvancedDisplay, Category = "Cutout")
	int32 CutoutId = 0;

	/**
	 * World box of the last apply, so meshes the cutout moved away from can be found and released. Visible (so CPF_Edit)
	 * because a construction script rerun recreates the component and carries over only editable properties: without it
	 * a Blueprint cutout forgot where it was and left its old hole in other actors' meshes.
	 */
	UPROPERTY(VisibleAnywhere, AdvancedDisplay, Category = "Cutout")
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

	/**
	 * Settings hash (see MakeDefinitionHash) of a Blueprint cutout when it was first seen. While its settings still match,
	 * its id is BaseCutoutId; once its Blueprint changes them it takes a new id. Visible (so CPF_Edit) to survive
	 * construction script reruns, like LastAppliedBounds.
	 */
	UPROPERTY(VisibleAnywhere, AdvancedDisplay, Category = "Cutout")
	int32 BaselineDefinitionHash = 0;

	/** Id a Blueprint cutout had before ids came from its SCS node (a CRC of its path): slots holding it are still its own. */
	int32 LegacyCutoutId = 0;

	/** Id of a Blueprint cutout from its actor and SCS node only: its id while its settings are unchanged, and its stable key. */
	int32 BaseCutoutId = 0;

	/** Path hash of the owning actor, low and high 23 bits (see WriterActorDataIndex). */
	int32 OwnerActorIdLow = 0;
	int32 OwnerActorIdHigh = 0;

	/** True when a slot holding Id belongs to this cutout (its id, its legacy id or its id before a settings change). */
	bool OwnsId(int32 Id) const { return Id != 0 && (Id == CutoutId || Id == LegacyCutoutId || Id == BaseCutoutId); }

	/** Key written next to the slot that stays the same when the id changes: BaseCutoutId, or the id of other cutouts. */
	int32 GetStableKey() const { return BaseCutoutId != 0 ? BaseCutoutId : CutoutId; }

	/** True when slot Slot of Target is this cutout's: by id, or by its writer record (written under an older id). */
	bool OwnsSlot(const UPrimitiveComponent* Target, int32 Slot) const;

#if WITH_EDITOR
	/** Copies the cutout settings of the Blueprint template over the instance's own values (SCS cutouts only). */
	bool SyncFromBlueprint();
#endif
	/** Hash of the settings that decide the cut: shape, size, mesh, inset, targets, collision, relative transform. */
	int32 MakeDefinitionHash() const;
	/**
	 * Blueprint cutouts: BaseCutoutId while the settings match BaselineDefinitionHash, else an id made from both.
	 * bTakeBaseline records the current settings as the baseline when none is saved yet.
	 */
	void UpdateBlueprintId(bool bTakeBaseline);

#if WITH_EDITOR
	/** Re-applies when the owning actor finishes an editor move (a child component gets no move notification of its own). */
	FDelegateHandle ActorMovedHandle;
	void OnActorMoved(AActor* MovedActor);
#endif

	void DestroyCaps();
	void ScheduleCapRebuild();
	void UpdateTargets(bool bClearOnly);
	void WriteSlot(UPrimitiveComponent* Target, int32 Slot) const;
	static void ClearSlot(UPrimitiveComponent* Target, int32 Slot);
	int32 FindOwnSlot(const UPrimitiveComponent* Target) const;
	static int32 FindFreeSlot(const UPrimitiveComponent* Target);
	static bool HasAnyCutout(const UPrimitiveComponent* Target);
	/** Clears the slots of Actor's meshes for which ShouldRelease(Target, Slot, Id) is true; returns how many. */
	static int32 ReleaseSlotsWhere(AActor* Actor, TFunctionRef<bool(const UPrimitiveComponent*, int32, int32)> ShouldRelease);
	/** Rebuilds, next frame, the fill of every other cutout holding a slot in Targets (a fill is cut by the other slots). */
	static void RefreshOtherCaps(const TArray<UPrimitiveComponent*>& Targets, const UTerCutoutComponent* Except);
	bool IsExcluded(const UPrimitiveComponent* Target) const;
	static void SwapToCutoutMaterials(UPrimitiveComponent* Target);
	static void RestoreMaterials(UPrimitiveComponent* Target);
	/** Turns off Affect Distance Field Lighting on a cut mesh (the distance field cannot show the cut). */
	static void DisableDistanceField(UPrimitiveComponent* Target);
	/** Turns it back on when the last cutout leaves the mesh, if DisableDistanceField turned it off. */
	static void RestoreDistanceField(UPrimitiveComponent* Target);
	void AssignNewId();
	/** Ticks only while the debug shape is shown. */
	void UpdateDebugTick();
	void DrawDebugShape() const;
};
