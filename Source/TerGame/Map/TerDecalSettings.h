// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TerDecalSettings.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UVolumeTexture;

/**
 * The two decal material families a Ter Decal can use. "Use Graffiti" on a Ter Decal limits its Decal Material
 * to instances of Graffiti Parent, off limits it to instances of Decal Parent.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Ter Decal"))
class TERGAME_API UTerDecalSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTerDecalSettings();

	/** Parent of the graffiti decals (one RGBA image: colour + alpha). */
	UPROPERTY(Config, EditAnywhere, Category = "Decal Families", meta = (AllowedClasses = "/Script/Engine.Material"))
	TSoftObjectPtr<UMaterialInterface> GraffitiParent;

	/** Parent of the regular surface decals (separate colour, mask and normal). */
	UPROPERTY(Config, EditAnywhere, Category = "Decal Families", meta = (AllowedClasses = "/Script/Engine.Material"))
	TSoftObjectPtr<UMaterialInterface> DecalParent;

	/** Masters that carry MF_TerCutout. Only materials under these are swapped to a cutout variant. */
	UPROPERTY(Config, EditAnywhere, Category = "Cutout", meta = (AllowedClasses = "/Script/Engine.Material"))
	TArray<TSoftObjectPtr<UMaterialInterface>> CutoutMasters;

	/** Where the Masked cutout variants of instances are created (one per source material). */
	UPROPERTY(Config, EditAnywhere, Category = "Cutout", meta = (ContentDir))
	FDirectoryPath CutoutVariantFolder;

	/**
	 * Closed meshes usable as a Mesh-shaped cutout. Each is baked once into its own slot of CutoutShapeAtlas;
	 * a Ter Cutout set to Mesh adds its mesh here automatically. The list order is the atlas slot order.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Cutout")
	TArray<TSoftObjectPtr<UStaticMesh>> CutoutShapes;

	/**
	 * Fill meshes of CutoutShapes, same order: the surface of each baked field (not the source mesh), so the fill
	 * meets the edge of the hole exactly. Written by the bake.
	 */
	UPROPERTY(Config, VisibleAnywhere, Category = "Cutout")
	TArray<TSoftObjectPtr<UStaticMesh>> CutoutCapMeshes;

	/** Volume texture holding the signed distance fields of CutoutShapes side by side along X. */
	UPROPERTY(Config, EditAnywhere, Category = "Cutout")
	TSoftObjectPtr<UVolumeTexture> CutoutShapeAtlas;

	/** Voxels per axis for each shape (memory per shape: Resolution^3 bytes). */
	UPROPERTY(Config, EditAnywhere, Category = "Cutout", meta = (ClampMin = "8", ClampMax = "128"))
	int32 CutoutShapeResolution = 48;

	virtual FName GetCategoryName() const override { return TEXT("Project"); }

	/** True when the material's base material is one of CutoutMasters. */
	bool IsCutoutCapable(const UMaterialInterface* Material) const;

	/** The parent for one family. */
	FSoftObjectPath GetFamilyParent(bool bGraffiti) const;

	/** True when Material is the family parent itself or an instance under it (any depth). Null counts as a match. */
	bool IsInFamily(const UMaterialInterface* Material, bool bGraffiti) const;
};
