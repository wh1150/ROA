// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerDecalSettings.h"

#include "Engine/StaticMesh.h"
#include "Engine/VolumeTexture.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstance.h"

UTerDecalSettings::UTerDecalSettings()
{
	GraffitiParent = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/MapAssets/Decal/Graffiti/Materials/M_grafiti.M_grafiti")));
	DecalParent = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/MapAssets/Favelas/Materials/MM/MM_Decal.MM_Decal")));
	CutoutMasters.Add(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/FutureSlums/Materials/MM_Base01.MM_Base01"))));
	CutoutMasters.Add(TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/FutureSlums/Materials/MM_Wall.MM_Wall"))));
	CutoutVariantFolder.Path = TEXT("/Game/MapAssets/Decal/Cutout/Generated");
	CutoutShapeAtlas = TSoftObjectPtr<UVolumeTexture>(FSoftObjectPath(TEXT("/Game/MapAssets/Decal/Cutout/VT_TerCutoutShapes.VT_TerCutoutShapes")));
}

bool UTerDecalSettings::IsCutoutCapable(const UMaterialInterface* Material) const
{
	const UMaterial* Base = Material ? const_cast<UMaterialInterface*>(Material)->GetBaseMaterial() : nullptr;
	if (!Base)
	{
		return false;
	}
	const FSoftObjectPath BasePath(Base);
	for (const TSoftObjectPtr<UMaterialInterface>& Master : CutoutMasters)
	{
		if (Master.ToSoftObjectPath() == BasePath)
		{
			return true;
		}
	}
	return false;
}

FSoftObjectPath UTerDecalSettings::GetFamilyParent(bool bGraffiti) const
{
	return bGraffiti ? GraffitiParent.ToSoftObjectPath() : DecalParent.ToSoftObjectPath();
}

bool UTerDecalSettings::IsInFamily(const UMaterialInterface* Material, bool bGraffiti) const
{
	if (!Material)
	{
		return true;
	}
	const FSoftObjectPath Parent = GetFamilyParent(bGraffiti);
	if (Parent.IsNull())
	{
		return true;
	}
	// Walk up the instance chain; the chain is short, the cap only guards against bad data.
	const UMaterialInterface* Current = Material;
	for (int32 Depth = 0; Current && Depth < 16; ++Depth)
	{
		if (FSoftObjectPath(Current) == Parent)
		{
			return true;
		}
		const UMaterialInstance* Instance = Cast<UMaterialInstance>(Current);
		Current = Instance ? Instance->Parent.Get() : nullptr;
	}
	return false;
}
