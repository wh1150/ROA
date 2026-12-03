// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Components/DecalComponent.h"
#include "TerDecalComponent.generated.h"

class UMaterialInstanceDynamic;

/**
 * How much of each side of the decal box is cut away, as a fraction of the box (0 = keep, 1 = everything).
 * Left/Right run along the decal's U axis (local Z), Top/Bottom along V (local Y). The editor box shows the kept area.
 */
USTRUCT(BlueprintType)
struct TERGAME_API FTerDecalClipping
{
	GENERATED_BODY()

	/** Cut from the U = 0 side (local -Z). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clipping", meta = (ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1"))
	float Left = 0.0f;

	/** Cut from the U = 1 side (local +Z). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clipping", meta = (ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1"))
	float Right = 0.0f;

	/** Cut from the V = 0 side (local -Y). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clipping", meta = (ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1"))
	float Top = 0.0f;

	/** Cut from the V = 1 side (local +Y). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clipping", meta = (ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "1"))
	float Bottom = 0.0f;

	bool IsZero() const { return Left <= 0.0f && Right <= 0.0f && Top <= 0.0f && Bottom <= 0.0f; }
};

/** One oriented box of an owner mesh, world space, already padded. */
struct FTerDecalOwnerBox
{
	FVector Center = FVector::ZeroVector;
	FVector Axes[3] = { FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector };
	FVector Extent = FVector::ZeroVector;

	bool Contains(const FVector& Point) const
	{
		const FVector Local = Point - Center;
		return FMath::Abs(Local | Axes[0]) <= Extent.X && FMath::Abs(Local | Axes[1]) <= Extent.Y && FMath::Abs(Local | Axes[2]) <= Extent.Z;
	}
};

/**
 * A decal component that keeps everything the engine decal does and adds:
 *  - a Use Graffiti switch that picks which material family the Decal Material may come from
 *    (graffiti parent or regular decal parent, set in Project Settings > Ter Decal),
 *  - a texture offset and rotation inside the decal box (drive the "Offset U" / "Offset V" / "Rotation" scalar parameters),
 *  - a clipping offset that cuts the decal from each side of the box ("Clip Left/Right/Top/Bottom"),
 *  - Only Owner Components, which keeps the decal on its own actor's static meshes ("Owner Box" parameters).
 *
 * In the editor it shows the decal actor icon, like a Decal Actor in the level viewport; clicking the icon selects the decal
 * (in a Blueprint viewport too), while clicks on the surface it projects onto still select that surface.
 *
 * The material the user picks is never overwritten. When an offset is needed a transient
 * dynamic instance is built from it and handed to the render proxy only.
 * The box is drawn in the editor by FTerDecalComponentVisualizer (TerEditor).
 */
UCLASS(ClassGroup = (Rendering, Ter), meta = (BlueprintSpawnableComponent, DisplayName = "Ter Decal"))
class TERGAME_API UTerDecalComponent : public UDecalComponent
{
	GENERATED_BODY()

public:
	UTerDecalComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	/** On: Decal Material must be a graffiti instance. Off: a regular decal instance. The material picker follows this. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Decal|Ter")
	bool bUseGraffiti = false;

	/** Moves the texture inside the decal box, as a fraction of the box. The part pushed out of the box is cut off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Decal|Ter", meta = (ClampMin = "-1", ClampMax = "1", UIMin = "-1", UIMax = "1"))
	FVector2D TextureOffset = FVector2D::ZeroVector;

	/** Rotates the texture inside the decal box around its own centre, in degrees. Corners leaving the box are cut off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Decal|Ter", meta = (ClampMin = "-180", ClampMax = "180", UIMin = "-180", UIMax = "180", Units = "Degrees"))
	float TextureRotation = 0.0f;

	/** Cuts the decal itself from each side of the box, independent of the texture offset and rotation. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Decal|Ter")
	FTerDecalClipping ClippingOffset;

	/**
	 * Only draw on static meshes of the actor this decal belongs to (for decals placed inside a house Blueprint).
	 * Approximate: each owner mesh (or instance) overlapping the box counts as its oriented bounding box, and the decal
	 * keeps the pixels inside any of them. Past MaxOwnerBoxes meshes, their boxes (cut to the decal box) are merged
	 * into MaxOwnerBoxes larger ones aligned with the decal. A surface of another actor that reaches inside an owner
	 * box (or a merged box) is still drawn on. An owner without static meshes
	 * (a Decal Actor) is not filtered. Needs the "Owner Box" parameters of MF_TerDecalOwnerMask in the material.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Decal|Ter")
	bool bOnlyOwnerComponents = true;

	UFUNCTION(BlueprintCallable, Category = "Decal|Ter")
	void SetOnlyOwnerComponents(bool bNewOnlyOwnerComponents);

	/** Number of owner boxes the material tests (MF_TerDecalOwnerMask). */
	static constexpr int32 MaxOwnerBoxes = 8;

	/** Grows each owner box by this much on every side (cm), so the owner's own surfaces never fall just outside. */
	static constexpr float OwnerBoxPadding = 2.0f;

	UFUNCTION(BlueprintCallable, Category = "Decal|Ter")
	void SetClippingOffset(const FTerDecalClipping& NewClipping);

	UFUNCTION(BlueprintCallable, Category = "Decal|Ter")
	void SetTextureOffset(FVector2D NewOffset);

	UFUNCTION(BlueprintCallable, Category = "Decal|Ter")
	void SetTextureRotation(float NewRotation);

	UFUNCTION(BlueprintCallable, Category = "Decal|Ter")
	void SetUseGraffiti(bool bNewUseGraffiti);

	/** The material the user picked (Decal Material). Never replaced by the dynamic instance. */
	UFUNCTION(BlueprintPure, Category = "Decal|Ter")
	UMaterialInterface* GetSourceMaterial() const;

	/** False when Decal Material belongs to the other family than Use Graffiti asks for. */
	UFUNCTION(BlueprintPure, Category = "Decal|Ter")
	bool IsMaterialInSelectedFamily() const;

	/** The material the decal is drawn with: the offset dynamic instance if one is in use, else the source material. */
	UFUNCTION(BlueprintPure, Category = "Decal|Ter")
	UMaterialInterface* GetRenderMaterial() const;

	/**
	 * Rebuilds the render material from the source material and the offset. SetDecalMaterial needs no call: the
	 * instance is rebuilt for the new material when the decal's render state is recreated. Call it only to read
	 * GetRenderMaterial in the same frame as SetDecalMaterial.
	 */
	UFUNCTION(BlueprintCallable, Category = "Decal|Ter")
	void RefreshRenderMaterial();

	static const FName OffsetUName;
	static const FName OffsetVName;
	static const FName RotationName;
	static const FName ClipLeftName;
	static const FName ClipRightName;
	static const FName ClipTopName;
	static const FName ClipBottomName;
	static const FName OwnerBoxCountName;

	/** Material parameter holding row Axis (0 = X, 1 = Y, 2 = Z) of owner box Index: "Owner Box <Index> <X|Y|Z>". */
	static FName GetOwnerBoxParameterName(int32 Index, int32 Axis);

	/** Boxes the owner filter currently uses (world space, padded), for tests and the editor. */
	const TArray<FTerDecalOwnerBox>& GetOwnerBoxes() const { return OwnerBoxes; }

	/** True when the decal is restricted to owner boxes (option on and the owner has static meshes). */
	bool IsOwnerFilterActive() const { return bOwnerFilterActive; }

	//~ UDecalComponent
	virtual UMaterialInstanceDynamic* CreateDynamicMaterialInstance() override;
	virtual void GetUsedMaterials(TArray<UMaterialInterface*>& OutMaterials, bool bGetDebugMaterials = false) const override;
	virtual FDeferredDecalProxy* CreateSceneProxy() override;
	virtual void SetMaterial(int32 ElementIndex, UMaterialInterface* InMaterial) override;
	virtual void OnRegister() override;
	virtual void CreateRenderState_Concurrent(FRegisterComponentContext* Context) override;
	virtual void OnUpdateTransform(EUpdateTransformFlags UpdateTransformFlags, ETeleportType Teleport) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual void CheckForErrors() override;
#endif

private:
	/** Built from the source material only while it is needed. Never saved. */
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<UMaterialInstanceDynamic> RenderMID;

#if WITH_EDITORONLY_DATA
	/** Gives the editor icon the decal icon and keeps it just in front of the projected surface. */
	void UpdateEditorIcon();
#endif

	/** Set by CreateDynamicMaterialInstance so the instance stays even with a zero offset. */
	bool bKeepRenderMID = false;

	/** Owner boxes found by the last UpdateOwnerBoxes. Never saved. */
	TArray<FTerDecalOwnerBox> OwnerBoxes;
	bool bOwnerFilterActive = false;

	/** Finds the owner meshes overlapping the decal box, merging their boxes down to MaxOwnerBoxes when needed. */
	void UpdateOwnerBoxes();

	/** Writes OwnerBoxes into the "Owner Box" parameters of RenderMID. */
	void WriteOwnerBoxes() const;

	/** True when an offset, rotation or clipping is set (or an instance was asked for), so the decal needs RenderMID. */
	bool NeedsRenderMID() const;

	/** Builds, updates or drops RenderMID to match the source material and the offsets. Does not touch the render state. */
	void UpdateRenderMID();
};
