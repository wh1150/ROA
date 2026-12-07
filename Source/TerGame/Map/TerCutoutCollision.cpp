// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerCutoutCollision.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Map/TerCutoutComponent.h"
#include "Map/TerCutoutShapes.h"
#include "Map/TerDecalSettings.h"
#include "TerLogChannels.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "DynamicMesh/MeshNormals.h"
#include "DynamicMeshToMeshDescription.h"
#include "Generators/MinimalBoxMeshGenerator.h"
#include "Generators/SphereGenerator.h"
#include "MeshDescription.h"
#include "MeshDescriptionToDynamicMesh.h"
#include "Misc/PackageName.h"
#include "Operations/MeshBoolean.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

namespace TerCutoutCollision
{
	const FName ProxyTag(TEXT("TerCutoutCollision"));

#if WITH_EDITOR
	using namespace UE::Geometry;

	/** Prefix of the tag that records the collision a cut mesh had before its proxy took over (the enum value follows). */
	static const FString CollisionOffPrefix(TEXT("TerCutoutCollisionOff_"));
	/**
	 * Prefix of the tag on a mesh whose cutters overlap its bounds but miss its geometry (the collision mesh name
	 * follows). It keeps its own collision, and the tag says so, so the next apply does not run the cut again.
	 */
	static const FString UncutPrefix(TEXT("TerCutoutCollisionUncut_"));

	/** One collision cutter, read back from a slot of the cut mesh's custom primitive data (world space). */
	struct FCutter
	{
		FVector Center = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
		FVector Extent = FVector::ZeroVector;
		float ShapeCode = 0.0f;
		float Inset = 0.0f;
	};

	static float ReadFloat(const UPrimitiveComponent* Target, int32 Index)
	{
		const TArray<float>& Data = Target->GetDefaultCustomPrimitiveData().Data;
		return Data.IsValidIndex(Index) ? Data[Index] : 0.0f;
	}

	/** The slots that hold a cutout with Cut Collision on. */
	static TArray<FCutter> ReadCutters(const UPrimitiveComponent* Target)
	{
		TArray<FCutter> Cutters;
		for (int32 Slot = 0; Slot < UTerCutoutComponent::SlotsPerMesh; ++Slot)
		{
			const int32 Base = Slot * UTerCutoutComponent::FloatsPerCutout;
			if (ReadFloat(Target, Base + 3) <= 0.5f || ReadFloat(Target, UTerCutoutComponent::CollisionDataIndex + Slot) <= 0.5f)
			{
				continue;
			}
			FCutter& Cutter = Cutters.AddDefaulted_GetRef();
			Cutter.Center = FVector(ReadFloat(Target, Base + 0), ReadFloat(Target, Base + 1), ReadFloat(Target, Base + 2));
			Cutter.ShapeCode = ReadFloat(Target, Base + 3);
			Cutter.Rotation = FQuat(ReadFloat(Target, Base + 4), ReadFloat(Target, Base + 5), ReadFloat(Target, Base + 6), ReadFloat(Target, Base + 7)).GetNormalized();
			Cutter.Extent = FVector(ReadFloat(Target, Base + 8), ReadFloat(Target, Base + 9), ReadFloat(Target, Base + 10));
			Cutter.Inset = ReadFloat(Target, UTerCutoutComponent::InsetDataIndex + Slot);
		}
		return Cutters;
	}

	static FString CollisionFolder()
	{
		FString Folder = GetDefault<UTerDecalSettings>()->CutoutVariantFolder.Path;
		if (Folder.IsEmpty())
		{
			Folder = TEXT("/Game/MapAssets/Decal/Cutout/Generated");
		}
		Folder.RemoveFromEnd(TEXT("/"));
		return Folder / TEXT("Collision");
	}

	/** Value rounded to Step and printed, with -0 printed as 0 (so equal cuts give equal text). */
	static FString Quantize(double Value, double Step)
	{
		const int64 Steps = FMath::RoundToInt64(Value / Step);
		return FString::Printf(TEXT("%lld"), Steps);
	}

	/**
	 * Asset name of the collision mesh: the source mesh, its scale and the cutters relative to it. The mesh is built in
	 * the target's local space, so the same cut on every placed copy of a house Blueprint shares one asset.
	 */
	static FString MakeMeshName(const UStaticMeshComponent* Target, const TArray<FCutter>& Cutters)
	{
		const UStaticMesh* Mesh = Target->GetStaticMesh();
		const FTransform& Transform = Target->GetComponentTransform();
		const FVector S = Transform.GetScale3D();
		FString Key = FString::Printf(TEXT("%s|%s,%s,%s"), *Mesh->GetPathName(),
			*Quantize(S.X, 1.e-3), *Quantize(S.Y, 1.e-3), *Quantize(S.Z, 1.e-3));
		const FQuat InverseRotation = Transform.GetRotation().Inverse();
		for (const FCutter& C : Cutters)
		{
			// Centre in the target's unscaled frame (scale is in the key already), rotation relative to the target.
			const FVector Local = InverseRotation.RotateVector(C.Center - Transform.GetLocation());
			FQuat Relative = InverseRotation * C.Rotation;
			Relative.Normalize();
			if (Relative.W < 0.0)
			{
				Relative = -Relative;
			}
			Key += FString::Printf(TEXT("|%d:%s,%s,%s:%s,%s,%s,%s:%s,%s,%s:%s"), FMath::RoundToInt(C.ShapeCode),
				*Quantize(Local.X, 0.1), *Quantize(Local.Y, 0.1), *Quantize(Local.Z, 0.1),
				*Quantize(Relative.X, 1.e-3), *Quantize(Relative.Y, 1.e-3), *Quantize(Relative.Z, 1.e-3), *Quantize(Relative.W, 1.e-3),
				*Quantize(C.Extent.X, 0.1), *Quantize(C.Extent.Y, 0.1), *Quantize(C.Extent.Z, 0.1), *Quantize(C.Inset, 0.01));
		}
		return FString::Printf(TEXT("SM_TerCutoutCol_%s_%08X"), *Mesh->GetName(), FCrc::StrCrc32(*Key));
	}

	static UStaticMeshComponent* FindProxy(const UStaticMeshComponent* Target)
	{
		const AActor* Owner = Target->GetOwner();
		if (!Owner)
		{
			return nullptr;
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Owner);
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			if (Mesh && Mesh->ComponentHasTag(ProxyTag) && Mesh->GetAttachParent() == Target)
			{
				return Mesh;
			}
		}
		return nullptr;
	}

	static int32 FindCollisionOffTag(const UPrimitiveComponent* Target)
	{
		for (int32 Index = 0; Index < Target->ComponentTags.Num(); ++Index)
		{
			if (Target->ComponentTags[Index].ToString().StartsWith(CollisionOffPrefix))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	/** The collision Target had before the cutout turned it off (its current setting when it is still on). */
	static ECollisionEnabled::Type OriginalCollision(const UPrimitiveComponent* Target)
	{
		const int32 Tag = FindCollisionOffTag(Target);
		if (Tag == INDEX_NONE)
		{
			return Target->GetCollisionEnabled();
		}
		const int32 Value = FCString::Atoi(*Target->ComponentTags[Tag].ToString().RightChop(CollisionOffPrefix.Len()));
		return static_cast<ECollisionEnabled::Type>(Value);
	}

	static void TurnOffCollision(UStaticMeshComponent* Target)
	{
		if (FindCollisionOffTag(Target) == INDEX_NONE)
		{
			Target->ComponentTags.Add(FName(CollisionOffPrefix + FString::FromInt(static_cast<int32>(Target->GetCollisionEnabled()))));
		}
		if (Target->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
		{
			Target->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}

	static void RestoreCollision(UStaticMeshComponent* Target)
	{
		const int32 Tag = FindCollisionOffTag(Target);
		if (Tag == INDEX_NONE)
		{
			return;
		}
		const ECollisionEnabled::Type Original = OriginalCollision(Target);
		Target->ComponentTags.RemoveAt(Tag);
		Target->SetCollisionEnabled(Original);
	}

	static void RemoveProxy(UStaticMeshComponent* Target)
	{
		if (UStaticMeshComponent* Proxy = FindProxy(Target))
		{
			if (AActor* Owner = Proxy->GetOwner())
			{
				Owner->Modify();
				Owner->RemoveInstanceComponent(Proxy);
			}
			Proxy->Modify();
			Proxy->DestroyComponent();
		}
	}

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

	static bool ToDynamicMesh(const UStaticMesh* Mesh, FDynamicMesh3& Out)
	{
		const FMeshDescription* Description = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		if (!Description)
		{
			return false;
		}
		FMeshDescriptionToDynamicMesh Converter;
		Converter.Convert(Description, Out);
		return Out.TriangleCount() > 0;
	}

	/**
	 * A cutter in Target's local space, shrunk by its hole inset like the shader does. The analytic shapes are unit
	 * meshes scaled to the extent; a baked mesh uses its fill mesh (the surface of the field, the same shape as the hole).
	 */
	static bool BuildCutter(const FCutter& Cutter, const FTransform& TargetTransform, FDynamicMesh3& Out)
	{
		const int32 Code = FMath::RoundToInt(Cutter.ShapeCode);
		FVector LocalCenter = FVector::ZeroVector;
		FVector Scale = (Cutter.Extent - FVector(Cutter.Inset)).ComponentMax(FVector(0.1));
		if (Code == static_cast<int32>(ETerCutoutShape::Sphere))
		{
			FSphereGenerator Sphere;
			Sphere.Radius = 1.0;
			Sphere.NumPhi = 17;
			Sphere.NumTheta = 32;
			Out = FDynamicMesh3(&Sphere.Generate());
		}
		else if (Code == static_cast<int32>(ETerCutoutShape::Box))
		{
			FMinimalBoxMeshGenerator Box;
			Box.Box = FOrientedBox3d(FFrame3d(), FVector3d(1.0));
			Out = FDynamicMesh3(&Box.Generate());
		}
		else
		{
			const UTerDecalSettings* Settings = GetDefault<UTerDecalSettings>();
			const int32 Slot = Code - static_cast<int32>(ETerCutoutShape::Mesh);
			UStaticMesh* Source = Settings->CutoutShapes.IsValidIndex(Slot) ? Settings->CutoutShapes[Slot].LoadSynchronous() : nullptr;
			UStaticMesh* Fill = Source ? TerCutoutShapes::GetCapMesh(Source) : nullptr;
			if (!Fill || !ToDynamicMesh(Fill, Out))
			{
				UE_LOG(LogTer, Warning, TEXT("TerCutout: no fill mesh for cutter shape slot %d; its collision cut is skipped."), Slot);
				return false;
			}
			// The field box maps to the cutter's extent, as in WriteSlot.
			const FBox LocalBox = TerCutoutShapes::GetShapeLocalBox(Source);
			LocalCenter = LocalBox.GetCenter();
			Scale = Scale / LocalBox.GetExtent().ComponentMax(FVector(KINDA_SMALL_NUMBER));
		}

		// The generators wind like converted static meshes; the fill mesh is turned to match them before it moves.
		FMinimalBoxMeshGenerator Reference;
		Reference.Box = FOrientedBox3d(FFrame3d(), FVector3d(1.0));
		const bool bReferencePositive = SignedVolume(FDynamicMesh3(&Reference.Generate())) > 0.0;
		if ((SignedVolume(Out) > 0.0) != bReferencePositive)
		{
			Out.ReverseOrientation(false);
		}

		for (const int32 VertexId : Out.VertexIndicesItr())
		{
			const FVector World = Cutter.Center + Cutter.Rotation.RotateVector((FVector(Out.GetVertex(VertexId)) - LocalCenter) * Scale);
			Out.SetVertex(VertexId, FVector3d(TargetTransform.InverseTransformPosition(World)));
		}
		// A mirrored target transform turns the cutter inside out on the way into its local space.
		if (TargetTransform.GetDeterminant() < 0.0)
		{
			Out.ReverseOrientation(false);
		}
		return true;
	}

	static void SaveAsset(UObject* Asset)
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

	static int32 FindUncutTag(const UPrimitiveComponent* Target)
	{
		for (int32 Index = 0; Index < Target->ComponentTags.Num(); ++Index)
		{
			if (Target->ComponentTags[Index].ToString().StartsWith(UncutPrefix))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	/**
	 * Finds the collision mesh by name or builds it (Target's LOD0 minus the cutters). Null when the cut fails, or when
	 * no cutter touches the geometry (bOutUncut; no asset is made then).
	 */
	static UStaticMesh* FindOrBuildMesh(const UStaticMeshComponent* Target, const TArray<FCutter>& Cutters, const FString& Name, bool& bOutUncut)
	{
		bOutUncut = false;
		const FString PackageName = CollisionFolder() / Name;
		if (UStaticMesh* Existing = LoadObject<UStaticMesh>(nullptr, *(PackageName + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			return Existing;
		}

		const UStaticMesh* Source = Target->GetStaticMesh();
		FDynamicMesh3 Work;
		if (!ToDynamicMesh(Source, Work))
		{
			UE_LOG(LogTer, Warning, TEXT("TerCutout: %s has no mesh description; %s keeps its collision."), *GetPathNameSafe(Source), *GetPathNameSafe(Target));
			return nullptr;
		}
		Work.DiscardAttributes();

		const FTransform& TargetTransform = Target->GetComponentTransform();
		bool bCut = false;
		for (const FCutter& Cutter : Cutters)
		{
			FDynamicMesh3 CutterMesh;
			if (!BuildCutter(Cutter, TargetTransform, CutterMesh))
			{
				continue;
			}
			FDynamicMesh3 Result;
			FMeshBoolean Boolean(&Work, &CutterMesh, &Result, FMeshBoolean::EBooleanOp::Difference);
			Boolean.bPutResultInInputSpace = true;
			// False means the cut left open seams (usual for open art meshes); the result is still the right surface.
			if (!Boolean.Compute())
			{
				UE_LOG(LogTer, Verbose, TEXT("TerCutout: the collision cut of %s left open edges."), *GetPathNameSafe(Target));
			}
			if (Result.TriangleCount() == 0)
			{
				UE_LOG(LogTer, Warning, TEXT("TerCutout: the collision cut of %s removed the whole mesh; it keeps its collision."), *GetPathNameSafe(Target));
				return nullptr;
			}
			// A cutter that misses the surface (only the world boxes overlap) leaves the mesh as it was.
			bCut |= Result.TriangleCount() != Work.TriangleCount() || Result.VertexCount() != Work.VertexCount();
			Work = MoveTemp(Result);
		}
		if (!bCut)
		{
			bOutUncut = true;
			return nullptr;
		}

		Work.DiscardTriangleGroups();
		Work.EnableAttributes();
		FMeshNormals::InitializeOverlayToPerVertexNormals(Work.Attributes()->PrimaryNormals(), false);
		FMeshDescription Description;
		FStaticMeshAttributes Attributes(Description);
		Attributes.Register();
		FDynamicMeshToMeshDescription Converter;
		Converter.Convert(&Work, Description);

		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();
		UStaticMesh* Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		Mesh->PreEditChange(nullptr);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Collision")));
		Mesh->SetNumSourceModels(1);
		FMeshBuildSettings& Build = Mesh->GetSourceModel(0).BuildSettings;
		Build.bRecomputeNormals = false;
		Build.bRecomputeTangents = false;
		Build.bGenerateLightmapUVs = false;
		Mesh->CreateMeshDescription(0, MoveTemp(Description));
		Mesh->CommitMeshDescription(0);
		// The cut surface itself is the collision: simple queries use it too.
		Mesh->CreateBodySetup();
		Mesh->GetBodySetup()->CollisionTraceFlag = CTF_UseComplexAsSimple;
		Mesh->Build(true);
		Mesh->PostEditChange();
		FAssetRegistryModule::AssetCreated(Mesh);
		SaveAsset(Mesh);
		UE_LOG(LogTer, Log, TEXT("TerCutout: built collision mesh %s (%d triangles) for %s."), *Name, Work.TriangleCount(), *GetPathNameSafe(Target));
		return Mesh;
	}

	static UStaticMeshComponent* CreateProxy(UStaticMeshComponent* Target)
	{
		AActor* Owner = Target->GetOwner();
		Owner->Modify();
		const FName Name = MakeUniqueObjectName(Owner, UStaticMeshComponent::StaticClass(), *(Target->GetName() + TEXT("_CutCollision")));
		UStaticMeshComponent* Proxy = NewObject<UStaticMeshComponent>(Owner, Name, RF_Transactional);
		Proxy->CreationMethod = EComponentCreationMethod::Instance;
		Proxy->ComponentTags.Add(ProxyTag);
		Proxy->SetMobility(Target->Mobility);
		Proxy->SetupAttachment(Target);
		// Collision only: never drawn, lit, merged into HLOD or seen by distance field lighting.
		Proxy->SetVisibility(false);
		Proxy->SetHiddenInGame(true);
		Proxy->SetCastShadow(false);
		Proxy->bAffectDistanceFieldLighting = false;
		Proxy->bEnableAutoLODGeneration = false;
		Owner->AddInstanceComponent(Proxy);
		Proxy->RegisterComponent();
		return Proxy;
	}

	void Update(UStaticMeshComponent* Target)
	{
		if (!Target || !Target->GetStaticMesh() || !Target->GetOwner())
		{
			return;
		}
		const TArray<FCutter> Cutters = ReadCutters(Target);
		UStaticMesh* Mesh = nullptr;
		FName UncutTag;
		if (!Cutters.IsEmpty())
		{
			if (Target->IsA<UInstancedStaticMeshComponent>())
			{
				UE_LOG(LogTer, Warning, TEXT("TerCutout: %s is instanced; Cut Collision does not apply to instanced meshes."), *GetPathNameSafe(Target));
			}
			else
			{
				const FString Name = MakeMeshName(Target, Cutters);
				const UStaticMeshComponent* Existing = FindProxy(Target);
				bool bUncut = false;
				Mesh = Existing && Existing->GetStaticMesh() && Existing->GetStaticMesh()->GetName() == Name
					? Existing->GetStaticMesh().Get() : FindOrBuildMesh(Target, Cutters, Name, bUncut);
				if (bUncut)
				{
					UncutTag = FName(UncutPrefix + Name);
				}
			}
		}

		const int32 OldUncut = FindUncutTag(Target);
		if (OldUncut != INDEX_NONE && Target->ComponentTags[OldUncut] != UncutTag)
		{
			Target->ComponentTags.RemoveAt(OldUncut);
		}
		if (!UncutTag.IsNone())
		{
			Target->ComponentTags.AddUnique(UncutTag);
		}

		if (!Mesh)
		{
			RemoveProxy(Target);
			RestoreCollision(Target);
			return;
		}

		UStaticMeshComponent* Proxy = FindProxy(Target);
		if (!Proxy)
		{
			Proxy = CreateProxy(Target);
		}
		Proxy->Modify();
		Proxy->SetStaticMesh(Mesh);
		// The cut mesh's collision settings, and its first material so the collision keeps its physical material.
		Proxy->SetMaterial(0, Target->GetMaterial(0));
		Proxy->SetCollisionProfileName(Target->GetCollisionProfileName(), false);
		Proxy->SetCollisionObjectType(Target->GetCollisionObjectType());
		Proxy->SetCollisionResponseToChannels(Target->GetCollisionResponseToChannels());
		Proxy->SetCollisionEnabled(OriginalCollision(Target));
		Proxy->SetCanEverAffectNavigation(Target->CanEverAffectNavigation());
		TurnOffCollision(Target);
	}

	bool IsUpToDate(const UStaticMeshComponent* Target)
	{
		if (!Target || !Target->GetStaticMesh())
		{
			return true;
		}
		const TArray<FCutter> Cutters = ReadCutters(Target);
		const UStaticMeshComponent* Proxy = FindProxy(Target);
		const int32 Uncut = FindUncutTag(Target);
		if (Cutters.IsEmpty() || Target->IsA<UInstancedStaticMeshComponent>())
		{
			return !Proxy && FindCollisionOffTag(Target) == INDEX_NONE && Uncut == INDEX_NONE;
		}
		const FString Name = MakeMeshName(Target, Cutters);
		if (Uncut != INDEX_NONE)
		{
			// Already found to be missed by exactly these cutters: nothing to build.
			return !Proxy && FindCollisionOffTag(Target) == INDEX_NONE && Target->ComponentTags[Uncut].ToString() == UncutPrefix + Name;
		}
		return Proxy && Proxy->GetStaticMesh() && Proxy->GetStaticMesh()->GetName() == Name
			&& Target->GetCollisionEnabled() == ECollisionEnabled::NoCollision;
	}
#endif
}
