// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/PCGTerSpawnShantyHouses.h"

#include "Map/TerShantyHouse.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Data/PCGBasePointData.h"
#include "Engine/StaticMesh.h"
#include "Helpers/PCGActorHelpers.h"
#include "Materials/MaterialInterface.h"
#include "Metadata/PCGMetadata.h"
#include "Metadata/PCGMetadataAttributeTpl.h"
#include "PCGComponent.h"
#include "PCGContext.h"
#include "PCGManagedResource.h"
#include "PCGCommon.h"
#include "StaticMeshResources.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerShantySpawn, Log, All);

FPCGElementPtr UPCGTerSpawnShantyHousesSettings::CreateElement() const
{
	return MakeShared<FPCGTerSpawnShantyHousesElement>();
}

namespace
{
	struct FGroup
	{
		UStaticMesh* Mesh = nullptr;
		TArray<TObjectPtr<UMaterialInterface>> Materials;
		bool bSmall = false;
		bool bMirrored = false;
		TArray<FTransform> Instances;
	};

	struct FBlueprintLayout
	{
		bool bValid = false;
		FBox Bounds = FBox(ForceInit);
		TArray<FTerShantyPiece> Pieces;
	};
}

bool FPCGTerSpawnShantyHousesElement::ExecuteInternal(FPCGContext* Context) const
{
	const UPCGTerSpawnShantyHousesSettings* Settings = Context->GetInputSettings<UPCGTerSpawnShantyHousesSettings>();
	check(Settings);
	Context->OutputData = Context->InputData;   // pass the points through

	UPCGComponent* PCGComp = Cast<UPCGComponent>(Context->ExecutionSource.Get());
	AActor* Target = PCGComp ? PCGComp->GetOwner() : nullptr;
	if (!Target) return true;

	UClass* StyleClass = Settings->StyleSource.LoadSynchronous();
	const ATerShantyHouse* Style = StyleClass ? StyleClass->GetDefaultObject<ATerShantyHouse>() : GetDefault<ATerShantyHouse>();

	// Group every piece of every house by what an instanced component cannot vary: mesh, materials, size class.
	TMap<FString, FGroup> Groups;
	TMap<FString, const UTerShantyHouseType*> TypeCache;
	TMap<FString, FBlueprintLayout> ClassCache;
	int32 Houses = 0, Skipped = 0;
	for (const FPCGTaggedData& Input : Context->InputData.GetInputsByPin(PCGPinConstants::DefaultInputLabel))
	{
		const UPCGBasePointData* Points = Cast<UPCGBasePointData>(Input.Data);
		if (!Points || !Points->Metadata) continue;
		const FPCGMetadataAttribute<FString>* TypeAttr = Points->Metadata->GetConstTypedAttribute<FString>(FName(TEXT("HouseType")));
		const FPCGMetadataAttribute<FString>* ClassAttr = Points->Metadata->GetConstTypedAttribute<FString>(FName(TEXT("ActorClass")));
		const FPCGMetadataAttribute<double>* FoundAttr = Points->Metadata->GetConstTypedAttribute<double>(FName(TEXT("FoundationDepth")));
		const FPCGMetadataAttribute<bool>* ActorAttr = Points->Metadata->GetConstTypedAttribute<bool>(FName(TEXT("bSpawnAsActor")));
		if (!TypeAttr && !ClassAttr) continue;
		const auto Tr = Points->GetConstTransformValueRange();
		const auto Ek = Points->GetConstMetadataEntryValueRange();
		for (int32 i = 0; i < Points->GetNumPoints(); ++i)
		{
			if (ActorAttr && ActorAttr->GetValueFromItemKey(Ek[i])) { ++Skipped; continue; }
			const FString ClassPath = ClassAttr ? ClassAttr->GetValueFromItemKey(Ek[i]) : FString();
			const FBlueprintLayout* Layout = nullptr;
			if (!ClassPath.IsEmpty())
			{
				Layout = ClassCache.Find(ClassPath);
				if (!Layout)
				{
					FBlueprintLayout& Entry = ClassCache.Add(ClassPath);
					FVector2D Front;
					FVector Door, Wire;
					Entry.bValid = ATerShantyHouse::GetBlueprintLayout(
						FSoftClassPath(ClassPath).TryLoadClass<ATerShantyHouse>(), Entry.Bounds, Front, Door, Wire, &Entry.Pieces);
					Layout = &Entry;
				}
			}
			const TArray<FTerShantyPiece>* Pieces = nullptr;
			FBox Bounds(ForceInit);
			if (Layout && Layout->bValid)
			{
				Pieces = &Layout->Pieces;
				Bounds = Layout->Bounds;
			}
			else if (TypeAttr)
			{
				const FString Path = TypeAttr->GetValueFromItemKey(Ek[i]);
				const UTerShantyHouseType** CachedType = TypeCache.Find(Path);
				if (!CachedType)
				{
					CachedType = &TypeCache.Add(Path, Cast<UTerShantyHouseType>(FSoftObjectPath(Path).TryLoad()));
				}
				if (const UTerShantyHouseType* Type = *CachedType)
				{
					Pieces = &Type->Pieces;
					Bounds = Type->LocalBounds;
				}
			}
			if (!Pieces) continue;
			const FTransform HouseTr = Tr[i];
			++Houses;
			for (const FTerShantyPiece& Pc : *Pieces)
			{
				if (!Pc.Mesh) continue;
				const FVector Size = Pc.Mesh->GetBoundingBox().GetSize() * Pc.Transform.GetScale3D().GetAbs();
				const bool bSmall = Size.GetMax() < Style->SmallPieceSize;
				const FTransform Instance = Pc.Transform * HouseTr;
				const bool bMirrored = Instance.GetDeterminant() < 0.0;
				FString Key = Pc.Mesh->GetPathName();
				for (const TObjectPtr<UMaterialInterface>& Material : Pc.Materials)
				{
					Key += TEXT("|");
					Key += Material ? Material->GetPathName() : TEXT("-");
				}
				Key += bSmall ? TEXT("|small") : TEXT("|large");
				if (bMirrored) Key += TEXT("|mirrored");
				FGroup& G = Groups.FindOrAdd(Key);
				if (!G.Mesh) { G.Mesh = Pc.Mesh; G.Materials = Pc.Materials; G.bSmall = bSmall; G.bMirrored = bMirrored; }
				G.Instances.Add(Instance);
			}
			// Foundation, sized like ATerShantyHouse::Rebuild does it.
			const double Depth = FoundAttr ? FoundAttr->GetValueFromItemKey(Ek[i]) : 0.0;
			UStaticMesh* FMesh = Style->FoundationMesh;
			if (Depth > 0.0 && FMesh && Bounds.IsValid)
			{
				const FBox& B = Bounds;
				const FVector MS = FMesh->GetBoundingBox().GetSize(), MC = FMesh->GetBoundingBox().GetCenter();
				if (MS.X > KINDA_SMALL_NUMBER && MS.Y > KINDA_SMALL_NUMBER && MS.Z > KINDA_SMALL_NUMBER)
				{
					const FVector Scale(B.GetSize().X * Style->FoundationInset / MS.X, B.GetSize().Y * Style->FoundationInset / MS.Y, Depth / MS.Z);
					const FVector Center(B.GetCenter().X, B.GetCenter().Y, B.Min.Z - Depth * 0.5);
					const bool bMirrored = HouseTr.GetDeterminant() < 0.0;
					const FString Key = FMesh->GetPathName() + (bMirrored ? TEXT("|foundation|mirrored") : TEXT("|foundation"));
					FGroup& G = Groups.FindOrAdd(Key);
					if (!G.Mesh) { G.Mesh = FMesh; G.Materials = { Style->FoundationMaterial }; G.bMirrored = bMirrored; }
					G.Instances.Add(FTransform(FQuat::Identity, Center - MC * Scale, Scale) * HouseTr);
				}
			}
		}
	}

	IPCGGraphExecutionSource* Source = Context->ExecutionSource.Get();
	int32 Components = 0, Instances = 0, DrawCalls = 0;
	for (TPair<FString, FGroup>& It : Groups)
	{
		FGroup& G = It.Value;
		FPCGISMComponentBuilderParams Params;
		Params.Descriptor.StaticMesh = G.Mesh;
		for (const TObjectPtr<UMaterialInterface>& M : G.Materials) Params.Descriptor.OverrideMaterials.Add(M.Get());
		Params.Descriptor.Mobility = EComponentMobility::Static;
		Params.Descriptor.bCastShadow = Style->bCastShadow;
		Params.Descriptor.bReverseCulling = G.bMirrored;
		const float Cull = G.bSmall ? (Style->CullDistance > 0.f ? FMath::Min(Style->CullDistance, Style->SmallPieceCullDistance) : Style->SmallPieceCullDistance) : Style->CullDistance;
		if (Cull > 0.f)
		{
			Params.Descriptor.InstanceEndCullDistance = (int32)Cull;
			Params.Descriptor.InstanceStartCullDistance = FMath::Max(0, (int32)Cull - 1000);
		}
		if (G.bSmall && !Style->bSmallPiecesCollide)
		{
			Params.Descriptor.BodyInstance.SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Params.Descriptor.bCanEverAffectNavigation = false;
		}
		Params.Descriptor.ComponentTags.Add(TEXT("ShantyGenPCG"));
		Params.SettingsCrc = Settings->GetSettingsCrc();
		Params.SettingsCrc.Combine(GetTypeHash(It.Key));
		UPCGManagedISMComponent* MISMC = UPCGActorHelpers::GetOrCreateManagedISMC(Target, Source, Params, Context);
		if (!MISMC) continue;
		MISMC->SetCrc(Context->DependenciesCrc);
		UInstancedStaticMeshComponent* ISMC = MISMC->GetComponent();
		if (!ISMC) continue;
		ISMC->AddInstances(G.Instances, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
		ISMC->UpdateBounds();
		++Components;
		Instances += G.Instances.Num();
		if (const FStaticMeshRenderData* RD = G.Mesh->GetRenderData(); RD && RD->LODResources.Num())
		{
			DrawCalls += RD->LODResources[0].Sections.Num();
		}
	}
	UE_LOG(LogTerShantySpawn, Log, TEXT("%s: %d houses -> %d instanced components, %d instances, ~%d draw calls at LOD0 (actor houses skipped %d)"),
		*Target->GetActorNameOrLabel(), Houses, Components, Instances, DrawCalls, Skipped);
	return true;
}
