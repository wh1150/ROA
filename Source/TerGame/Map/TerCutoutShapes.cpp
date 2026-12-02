// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerCutoutShapes.h"

#include "Engine/StaticMesh.h"
#include "Map/TerDecalSettings.h"
#include "TerLogChannels.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Async/ParallelFor.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "DynamicMesh/MeshNormals.h"
#include "DynamicMeshToMeshDescription.h"
#include "Engine/VolumeTexture.h"
#include "Generators/MarchingCubes.h"
#include "MeshDescription.h"
#include "MeshDescriptionToDynamicMesh.h"
#include "StaticMeshAttributes.h"
#include "Misc/PackageName.h"
#include "Spatial/FastWinding.h"
#include "Spatial/MeshAABBTree3.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

namespace TerCutoutShapes
{
	/** Margin around the mesh bounds, so the field reaches positive values before the slot edge. */
	static constexpr double BoxMargin = 1.15;

	FBox GetShapeLocalBox(const UStaticMesh* Mesh)
	{
		if (!Mesh)
		{
			return FBox(FVector(-50.0), FVector(50.0));
		}
		const FBox Bounds = Mesh->GetBoundingBox();
		const FVector Half = Bounds.GetExtent().ComponentMax(FVector(0.5)) * BoxMargin;
		return FBox(Bounds.GetCenter() - Half, Bounds.GetCenter() + Half);
	}

	int32 FindShapeSlot(const UStaticMesh* Mesh)
	{
		if (!Mesh)
		{
			return INDEX_NONE;
		}
		const FSoftObjectPath Path(Mesh);
		const TArray<TSoftObjectPtr<UStaticMesh>>& Shapes = GetDefault<UTerDecalSettings>()->CutoutShapes;
		for (int32 Index = 0; Index < Shapes.Num(); ++Index)
		{
			if (Shapes[Index].ToSoftObjectPath() == Path)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

#if WITH_EDITOR
	using namespace UE::Geometry;

	/** Six times the signed volume; its sign tells which way the triangles wind. */
	static double SignedVolume(const FDynamicMesh3& Mesh)
	{
		double Volume = 0.0;
		for (const int32 TriangleId : Mesh.TriangleIndicesItr())
		{
			FVector3d A, B, C;
			Mesh.GetTriVertices(TriangleId, A, B, C);
			Volume += A.Dot(B.Cross(C));
		}
		return Volume;
	}

	/** Bakes one shape into Out (Resolution^3, x fastest) as G8 signed distance. OutVolume: the source's signed volume. */
	static bool BakeShape(UStaticMesh* Mesh, int32 Resolution, TArray<uint8>& Out, double& OutVolume)
	{
		OutVolume = 0.0;
		Out.Init(255, Resolution * Resolution * Resolution);
		const FMeshDescription* Description = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		if (!Description)
		{
			UE_LOG(LogTer, Warning, TEXT("TerCutout: %s has no mesh description; its slot stays empty."), *GetPathNameSafe(Mesh));
			return false;
		}

		FDynamicMesh3 Dynamic;
		FMeshDescriptionToDynamicMesh Converter;
		Converter.Convert(Description, Dynamic);
		if (Dynamic.TriangleCount() == 0)
		{
			return false;
		}
		OutVolume = SignedVolume(Dynamic);
		TMeshAABBTree3<FDynamicMesh3> Spatial(&Dynamic);
		TFastWindingTree<FDynamicMesh3> Winding(&Spatial);

		const FBox Box = GetShapeLocalBox(Mesh);
		const FVector Center = Box.GetCenter();
		const FVector Half = Box.GetExtent();
		const double Normalize = Half.GetMax();

		ParallelFor(Resolution, [&](int32 Z)
		{
			for (int32 Y = 0; Y < Resolution; ++Y)
			{
				for (int32 X = 0; X < Resolution; ++X)
				{
					// Voxel centres span the box, matching the shader's slot mapping.
					const FVector N(
						-1.0 + (2.0 * X + 1.0) / Resolution,
						-1.0 + (2.0 * Y + 1.0) / Resolution,
						-1.0 + (2.0 * Z + 1.0) / Resolution);
					const FVector3d P = Center + N * Half;
					double DistSqr = 0.0;
					Spatial.FindNearestTriangle(P, DistSqr);
					double Signed = FMath::Sqrt(DistSqr) / Normalize;
					if (Winding.IsInside(P))
					{
						Signed = -Signed;
					}
					Out[X + Resolution * (Y + Resolution * Z)] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt((0.5 + 0.5 * Signed) * 255.0), 0, 255));
				}
			}
		});
		return true;
	}

	static void SavePackageOf(UObject* Asset)
	{
		UPackage* Package = Asset->GetPackage();
		Package->MarkPackageDirty();
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		if (!UPackage::SavePackage(Package, Asset, *Filename, SaveArgs))
		{
			UE_LOG(LogTer, Warning, TEXT("TerCutout: could not save %s"), *Package->GetName());
		}
	}

	/**
	 * The fill mesh of one shape: the 0.5 surface of its baked grid, extracted with marching cubes over the voxel
	 * centres and interpolated linearly between them, the way the GPU filters the atlas. The hole and the fill then
	 * share one surface. Vertices are in the source mesh's local space, like the source mesh.
	 */
	static UStaticMesh* BuildCapMesh(UStaticMesh* Mesh, const TArray<uint8>& Grid, int32 Resolution, double SourceVolume)
	{
		const int32 R = Resolution;
		auto Value = [&Grid, R](int32 X, int32 Y, int32 Z)
		{
			X = FMath::Clamp(X, 0, R - 1); Y = FMath::Clamp(Y, 0, R - 1); Z = FMath::Clamp(Z, 0, R - 1);
			return Grid[X + R * (Y + R * Z)] / 255.0 * 2.0 - 1.0;
		};

		FMarchingCubes Cubes;
		Cubes.CubeSize = 1.0;
		Cubes.Bounds = FAxisAlignedBox3d(FVector3d::Zero(), FVector3d(R - 1));
		Cubes.IsoValue = 0.0;
		Cubes.bParallelCompute = true;
		Cubes.Implicit = [&Value](FVector3d P)
		{
			// Trilinear interpolation in voxel index space (voxel centres at integers).
			const int32 X = FMath::FloorToInt32(P.X), Y = FMath::FloorToInt32(P.Y), Z = FMath::FloorToInt32(P.Z);
			const double FX = P.X - X, FY = P.Y - Y, FZ = P.Z - Z;
			const double C00 = FMath::Lerp(Value(X, Y, Z), Value(X + 1, Y, Z), FX);
			const double C10 = FMath::Lerp(Value(X, Y + 1, Z), Value(X + 1, Y + 1, Z), FX);
			const double C01 = FMath::Lerp(Value(X, Y, Z + 1), Value(X + 1, Y, Z + 1), FX);
			const double C11 = FMath::Lerp(Value(X, Y + 1, Z + 1), Value(X + 1, Y + 1, Z + 1), FX);
			return FMath::Lerp(FMath::Lerp(C00, C10, FY), FMath::Lerp(C01, C11, FY), FZ);
		};
		Cubes.Generate();
		if (Cubes.Triangles.Num() == 0)
		{
			UE_LOG(LogTer, Warning, TEXT("TerCutout: the field of %s has no surface; no fill mesh."), *GetPathNameSafe(Mesh));
			return nullptr;
		}

		FDynamicMesh3 Surface(&Cubes);
		// Voxel index -> mesh local space (voxel centres span the shape box, as in BakeShape and the shader).
		const FBox Box = GetShapeLocalBox(Mesh);
		const FVector3d Center = Box.GetCenter();
		const FVector3d Half = Box.GetExtent();
		for (const int32 VertexId : Surface.VertexIndicesItr())
		{
			const FVector3d I = Surface.GetVertex(VertexId);
			const FVector3d N = (I * 2.0 + FVector3d::One()) / R - FVector3d::One();
			Surface.SetVertex(VertexId, Center + N * Half);
		}
		// Wind like the source mesh, whatever its convention (the fill material draws the back faces).
		if ((SignedVolume(Surface) < 0.0) != (SourceVolume < 0.0))
		{
			Surface.ReverseOrientation(false);
		}
		Surface.EnableAttributes();
		FMeshNormals::InitializeOverlayToPerVertexNormals(Surface.Attributes()->PrimaryNormals(), false);

		FString Folder = GetDefault<UTerDecalSettings>()->CutoutVariantFolder.Path;
		if (Folder.IsEmpty())
		{
			Folder = TEXT("/Game/MapAssets/Decal/Cutout/Generated");
		}
		Folder.RemoveFromEnd(TEXT("/"));
		const FString Name = FString::Printf(TEXT("SM_TerCutoutCap_%s_%08X"), *Mesh->GetName(), FCrc::StrCrc32(*Mesh->GetPathName()));
		const FString PackageName = Folder / Name;
		// An existing fill mesh is overwritten in place; its package must be fully loaded before it can be saved again.
		UStaticMesh* Cap = LoadObject<UStaticMesh>(nullptr, *(PackageName + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UPackage* Package = Cap ? Cap->GetPackage() : CreatePackage(*PackageName);
		Package->FullyLoad();
		const bool bCreated = Cap == nullptr;
		if (bCreated)
		{
			Cap = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		}

		FMeshDescription Description;
		FStaticMeshAttributes Attributes(Description);
		Attributes.Register();
		FDynamicMeshToMeshDescription Converter;
		Converter.Convert(&Surface, Description);

		Cap->PreEditChange(nullptr);
		if (Cap->GetStaticMaterials().Num() == 0)
		{
			Cap->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Fill")));
		}
		Cap->SetNumSourceModels(1);
		FMeshBuildSettings& Build = Cap->GetSourceModel(0).BuildSettings;
		Build.bRecomputeNormals = false;
		Build.bRecomputeTangents = true;
		Build.bGenerateLightmapUVs = false;
		Cap->CreateMeshDescription(0, MoveTemp(Description));
		Cap->CommitMeshDescription(0);
		Cap->Build(true);
		Cap->PostEditChange();
		if (bCreated)
		{
			FAssetRegistryModule::AssetCreated(Cap);
		}
		SavePackageOf(Cap);
		return Cap;
	}

	static UVolumeTexture* GetOrCreateAtlas()
	{
		const FSoftObjectPath Path = GetDefault<UTerDecalSettings>()->CutoutShapeAtlas.ToSoftObjectPath();
		if (Path.IsNull())
		{
			return nullptr;
		}
		if (UVolumeTexture* Existing = Cast<UVolumeTexture>(Path.TryLoad()))
		{
			return Existing;
		}
		UPackage* Package = CreatePackage(*Path.GetLongPackageName());
		UVolumeTexture* Atlas = NewObject<UVolumeTexture>(Package, *Path.GetAssetName(), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(Atlas);
		return Atlas;
	}

	bool RebakeAtlas()
	{
		UTerDecalSettings* Settings = GetMutableDefault<UTerDecalSettings>();
		UVolumeTexture* Atlas = GetOrCreateAtlas();
		if (!Atlas)
		{
			return false;
		}
		const int32 Resolution = FMath::Clamp(Settings->CutoutShapeResolution, 8, 128);
		const int32 Slots = FMath::Max(1, Settings->CutoutShapes.Num());
		const int32 Width = Resolution * Slots;

		TArray<uint8> Data;
		Data.Init(255, Width * Resolution * Resolution);
		TArray<uint8> Shape;
		Settings->CutoutCapMeshes.SetNum(Settings->CutoutShapes.Num());
		for (int32 Slot = 0; Slot < Settings->CutoutShapes.Num(); ++Slot)
		{
			UStaticMesh* Mesh = Settings->CutoutShapes[Slot].LoadSynchronous();
			double SourceVolume = 0.0;
			if (!BakeShape(Mesh, Resolution, Shape, SourceVolume))
			{
				Settings->CutoutCapMeshes[Slot].Reset();
				continue;
			}
			Settings->CutoutCapMeshes[Slot] = BuildCapMesh(Mesh, Shape, Resolution, SourceVolume);
			for (int32 Z = 0; Z < Resolution; ++Z)
			{
				for (int32 Y = 0; Y < Resolution; ++Y)
				{
					FMemory::Memcpy(&Data[Slot * Resolution + Width * (Y + Resolution * Z)],
						&Shape[Resolution * (Y + Resolution * Z)], Resolution);
				}
			}
		}

		Atlas->PreEditChange(nullptr);
		Atlas->Source.Init(Width, Resolution, Resolution, 1, TSF_G8, Data.GetData());
		Atlas->SRGB = false;
		Atlas->CompressionSettings = TC_Grayscale;
		Atlas->MipGenSettings = TMGS_NoMipmaps;
		Atlas->Filter = TF_Bilinear;
		Atlas->AddressMode = TA_Clamp;
		Atlas->NeverStream = true;
		Atlas->PostEditChange();
		SavePackageOf(Atlas);
		Settings->TryUpdateDefaultConfigFile();
		UE_LOG(LogTer, Log, TEXT("TerCutout: baked %d shape(s) and their fill meshes at %d^3 into %s."),
			Settings->CutoutShapes.Num(), Resolution, *Atlas->GetPackage()->GetName());
		return true;
	}

	UStaticMesh* GetCapMesh(UStaticMesh* Mesh)
	{
		const int32 Slot = FindShapeSlot(Mesh);
		if (Slot == INDEX_NONE)
		{
			return nullptr;
		}
		const UTerDecalSettings* Settings = GetDefault<UTerDecalSettings>();
		static bool bRebakedForMissingCaps = false;
		if (!bRebakedForMissingCaps && (!Settings->CutoutCapMeshes.IsValidIndex(Slot) || Settings->CutoutCapMeshes[Slot].IsNull()))
		{
			// Baked before fill meshes existed: rebake once per session to create them.
			bRebakedForMissingCaps = true;
			RebakeAtlas();
		}
		return Settings->CutoutCapMeshes.IsValidIndex(Slot) ? Settings->CutoutCapMeshes[Slot].LoadSynchronous() : nullptr;
	}

	int32 EnsureShape(UStaticMesh* Mesh)
	{
		if (!Mesh)
		{
			return INDEX_NONE;
		}
		int32 Slot = FindShapeSlot(Mesh);
		if (Slot != INDEX_NONE)
		{
			return Slot;
		}
		UTerDecalSettings* Settings = GetMutableDefault<UTerDecalSettings>();
		Slot = Settings->CutoutShapes.Add(TSoftObjectPtr<UStaticMesh>(Mesh));
		Settings->TryUpdateDefaultConfigFile();
		RebakeAtlas();
		return Slot;
	}

	static FAutoConsoleCommand RebakeCommand(TEXT("Ter.Cutout.RebakeShapes"),
		TEXT("Rebakes the mesh cutout shape atlas from Project Settings > Ter Decal > Cutout Shapes."),
		FConsoleCommandDelegate::CreateLambda([] { RebakeAtlas(); }));
#endif
}
