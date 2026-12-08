// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerCutoutComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "DrawDebugHelpers.h"
#include "Components/LineBatchComponent.h"
#include "StaticMeshResources.h"
#include "Engine/Engine.h"
#include "Hash/CityHash.h"
#include "EditorSupportDelegates.h"
#include "EngineUtils.h"
#include "UObject/UObjectIterator.h"
#include "Map/TerCutoutCollision.h"
#include "Map/TerCutoutShapes.h"
#include "Map/TerShantyHouse.h"
#include "Map/TerDecalSettings.h"
#include "Materials/MaterialInstanceConstant.h"
#include "SceneTypes.h"
#include "TerLogChannels.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DelayedAutoRegister.h"
#include "ScopedTransaction.h"
#include "WorldPartition/HLOD/HLODActor.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHelpers.h"
#include "WorldPartition/WorldPartitionActorDescInstance.h"
#include "LevelInstance/LevelInstanceActor.h"
#include "PackedLevelActor/PackedLevelActor.h"
#include "Engine/LevelStreaming.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

/** The actors of a world, loaded or not, by path hash (see UTerCutoutComponent::WriterActorDataIndex). */
struct FTerCutoutWriterIndex
{
	TSet<uint64> Known;
	TMap<uint64, AActor*> Loaded;
	/** False when some actors cannot be listed (an unloaded streaming level or level instance): no writer counts as gone. */
	bool bComplete = false;

	static uint64 Key(int32 Low, int32 High) { return (static_cast<uint64>(static_cast<uint32>(High)) << 32) | static_cast<uint32>(Low); }
};

namespace TerCutout
{
	static const FName CapTag(TEXT("TerCutoutCap"));
	/** House service drops (TerSlumUtilities::RefreshHousePowerDrop): never cut, see UpdateTargets. */
	static const FName PowerDropTag(TEXT("ShantyPowerDrop"));
	/** Put on a cut mesh whose Affect Distance Field Lighting the cutout turned off, so the release turns it back on. */
	static const FName DistanceFieldOffTag(TEXT("TerCutoutDistanceFieldOff"));

	static int32 SlotBase(int32 Slot) { return Slot * UTerCutoutComponent::FloatsPerCutout; }

	/**
	 * Fill mesh custom data (36 floats at most): 0..11 hold the other cutout slot of the cut mesh and 24 its inset, in the
	 * layout MF_TerCutout reads as its first slot, so that cutout cuts the fill too. The cut mesh's box takes the second
	 * slot's place from here: centre at 12..14, rotation at 16..19, extent at 20..22 (MM_TerCutoutCap). 15 stays 0, which
	 * MF_TerCutout reads as an empty second slot.
	 */
	static constexpr int32 CapBoxDataIndex = UTerCutoutComponent::FloatsPerCutout;
	static_assert(UTerCutoutComponent::SlotsPerMesh == 2, "A fill copies the one other slot of its mesh.");

	/** Path hash split in two 23-bit halves (each exact in a float), so different actors practically never share it. */
	static void MakeActorId(const FString& Path, int32& OutLow, int32& OutHigh)
	{
		const uint64 Hash = CityHash64(reinterpret_cast<const char*>(*Path), Path.Len() * sizeof(TCHAR));
		OutLow = FMath::Max(static_cast<int32>(Hash & ((1u << 23) - 1)), 1);
		OutHigh = static_cast<int32>((Hash >> 23) & ((1u << 23) - 1));
	}

	static float ReadFloat(const UPrimitiveComponent* Target, int32 Index)
	{
		const TArray<float>& Data = Target->GetDefaultCustomPrimitiveData().Data;
		return Data.IsValidIndex(Index) ? Data[Index] : 0.0f;
	}

	/**
	 * Edges of Mesh's LOD0 in mesh space, two points per edge, welded by position so each is listed once. Built once per
	 * mesh for the debug wireframe. Empty when the vertex data is not on the CPU (a cooked mesh without Allow CPU Access).
	 */
	static const TArray<FVector3f>& GetDebugEdges(const UStaticMesh* Mesh)
	{
		// Keyed with the render data too, so a reimported or rebuilt mesh gets its edges again.
		static TMap<TObjectKey<UStaticMesh>, TPair<const FStaticMeshRenderData*, TArray<FVector3f>>> Cache;
		const FStaticMeshRenderData* RenderData = Mesh->GetRenderData();
		TPair<const FStaticMeshRenderData*, TArray<FVector3f>>& Entry = Cache.FindOrAdd(Mesh);
		TArray<FVector3f>& Points = Entry.Value;
		if (Entry.Key == RenderData && RenderData)
		{
			return Points;
		}
		Entry.Key = RenderData;
		Points.Reset();
		if (!RenderData || RenderData->LODResources.IsEmpty())
		{
			return Points;
		}
		const FStaticMeshLODResources& LOD = RenderData->LODResources[0];
		const FPositionVertexBuffer& Positions = LOD.VertexBuffers.PositionVertexBuffer;
		const FIndexArrayView Indices = LOD.IndexBuffer.GetArrayView();
		if (Positions.GetAllocatedSize() == 0 || Indices.Num() == 0)
		{
			return Points;
		}
		// Vertices are split along UV and normal seams: weld them by position so each edge is drawn once.
		TMap<FVector3f, uint32> Welded;
		TArray<uint32> Remap;
		Remap.SetNumUninitialized(Positions.GetNumVertices());
		for (uint32 Vertex = 0; Vertex < Positions.GetNumVertices(); ++Vertex)
		{
			Remap[Vertex] = Welded.FindOrAdd(Positions.VertexPosition(Vertex), static_cast<uint32>(Welded.Num()));
		}
		TSet<uint64> Edges;
		for (int32 Index = 0; Index + 2 < Indices.Num(); Index += 3)
		{
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const uint32 A = Indices[Index + Corner];
				const uint32 B = Indices[Index + (Corner + 1) % 3];
				const uint32 WA = Remap[A];
				const uint32 WB = Remap[B];
				bool bAlreadyIn = false;
				if (WA != WB)
				{
					Edges.Add((static_cast<uint64>(FMath::Min(WA, WB)) << 32) | FMath::Max(WA, WB), &bAlreadyIn);
				}
				if (WA != WB && !bAlreadyIn)
				{
					Points.Add(Positions.VertexPosition(A));
					Points.Add(Positions.VertexPosition(B));
				}
			}
		}
		return Points;
	}

	/** Cutout id from a key: kept within 23 bits so the float in custom primitive data holds it exactly. Never 0 (free). */
	static int32 MakeId(const FString& Key)
	{
		return FMath::Max(static_cast<int32>(FCrc::StrCrc32(*Key) & ((1u << 23) - 1)), 1);
	}

#if WITH_EDITOR
	static FString VariantFolder()
	{
		FString Folder = GetDefault<UTerDecalSettings>()->CutoutVariantFolder.Path;
		if (Folder.IsEmpty())
		{
			Folder = TEXT("/Game/MapAssets/Decal/Cutout/Generated");
		}
		Folder.RemoveFromEnd(TEXT("/"));
		return Folder;
	}

	/** A Masked child instance created by this system (lives in the variant folder). */
	static bool IsVariant(const UMaterialInterface* Material)
	{
		const UMaterialInstance* Instance = Cast<UMaterialInstance>(Material);
		return Instance && Instance->Parent && Instance->GetPackage()->GetName().StartsWith(VariantFolder() + TEXT("/"));
	}

	static void SaveVariant(UMaterialInstanceConstant* Variant)
	{
		UPackage* Package = Variant->GetPackage();
		Package->MarkPackageDirty();
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		if (!UPackage::SavePackage(Package, Variant, *Filename, SaveArgs))
		{
			UE_LOG(LogTer, Warning, TEXT("TerCutout: could not save %s"), *Package->GetName());
		}
	}

	/**
	 * Masked blend, and the texture alpha only where the source already used it: an Opaque source never showed its
	 * BaseColor alpha, so its variant must not start cutting holes with it. Returns true when something changed.
	 */
	static bool ConfigureVariant(UMaterialInstanceConstant* Variant, UMaterialInterface* Source)
	{
		static const FName UseAlphaName(TEXT("TerCutout Use Texture Alpha"));
		const bool bWantAlpha = Source->GetBlendMode() == BLEND_Masked;
		bool bChanged = false;
		if (!Variant->BasePropertyOverrides.bOverride_BlendMode || Variant->BasePropertyOverrides.BlendMode != BLEND_Masked)
		{
			Variant->BasePropertyOverrides.bOverride_BlendMode = true;
			Variant->BasePropertyOverrides.BlendMode = BLEND_Masked;
			bChanged = true;
		}
		bool bCurrentAlpha = true;
		FGuid Unused;
		Variant->GetStaticSwitchParameterValue(FHashedMaterialParameterInfo(UseAlphaName), bCurrentAlpha, Unused);
		if (bCurrentAlpha != bWantAlpha)
		{
			Variant->SetStaticSwitchParameterValueEditorOnly(FMaterialParameterInfo(UseAlphaName), bWantAlpha);
			bChanged = true;
		}
		if (bChanged)
		{
			Variant->PostEditChange();
		}
		return bChanged;
	}

	/** Finds or creates <Source>_Cutout_<hash>: a Masked child of Source (see ConfigureVariant). Saved immediately. */
	static UMaterialInterface* GetOrCreateVariant(UMaterialInterface* Source)
	{
		if (!Source || IsVariant(Source))
		{
			return Source;
		}
		const FString SourcePath = Source->GetPathName();
		const FString Name = FString::Printf(TEXT("%s_Cutout_%08X"), *Source->GetName(), FCrc::StrCrc32(*SourcePath));
		const FString PackageName = VariantFolder() / Name;

		if (UMaterialInstanceConstant* Existing = LoadObject<UMaterialInstanceConstant>(nullptr, *(PackageName + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			if (ConfigureVariant(Existing, Source))
			{
				SaveVariant(Existing);
			}
			return Existing;
		}

		UPackage* Package = CreatePackage(*PackageName);
		UMaterialInstanceConstant* Variant = NewObject<UMaterialInstanceConstant>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		Variant->SetParentEditorOnly(Source);
		ConfigureVariant(Variant, Source);
		Variant->PostEditChange();
		FAssetRegistryModule::AssetCreated(Variant);
		SaveVariant(Variant);
		return Variant;
	}

	/** Guid of the SCS node that created Component (its own Blueprint or a parent's), or an invalid guid. */
	static FGuid FindScsGuid(const UActorComponent* Component)
	{
		const AActor* Owner = Component->GetOwner();
		for (const UClass* Class = Owner ? Owner->GetClass() : nullptr; Class; Class = Class->GetSuperClass())
		{
			const UBlueprintGeneratedClass* BlueprintClass = Cast<UBlueprintGeneratedClass>(Class);
			const USCS_Node* Node = BlueprintClass && BlueprintClass->SimpleConstructionScript
				? BlueprintClass->SimpleConstructionScript->FindSCSNode(Component->GetFName()) : nullptr;
			if (Node)
			{
				return Node->VariableGuid;
			}
		}
		return FGuid();
	}

	static bool IsEditorWorld(const UWorld* World)
	{
		return World && World->IsEditorWorld() && !World->IsGameWorld();
	}

	/** Lists World's actors: the loaded ones, and with World Partition the unloaded ones too. */
	static FTerCutoutWriterIndex BuildWriterIndex(UWorld* World)
	{
		FTerCutoutWriterIndex Index;
		if (!World)
		{
			return Index;
		}
		int32 Low = 0, High = 0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			MakeActorId(It->GetPathName(), Low, High);
			const uint64 Key = FTerCutoutWriterIndex::Key(Low, High);
			Index.Known.Add(Key);
			Index.Loaded.Add(Key, *It);
		}
		Index.bComplete = true;
		if (UWorldPartition* WorldPartition = World->GetWorldPartition())
		{
			FWorldPartitionHelpers::ForEachActorDescInstance(WorldPartition, AActor::StaticClass(), [&](const FWorldPartitionActorDescInstance* Desc)
			{
				MakeActorId(Desc->GetActorSoftPath().ToString(), Low, High);
				Index.Known.Add(FTerCutoutWriterIndex::Key(Low, High));
				// The actors inside an unloaded level instance are not listed here.
				const UClass* Class = Desc->GetActorNativeClass();
				if (Class && Class->IsChildOf<ALevelInstance>() && !Class->IsChildOf<APackedLevelActor>() && !Desc->IsLoaded())
				{
					Index.bComplete = false;
				}
				return true;
			});
		}
		for (const ULevelStreaming* Streaming : World->GetStreamingLevels())
		{
			if (Streaming && !Streaming->GetLoadedLevel())
			{
				Index.bComplete = false;
			}
		}
		return Index;
	}

	/** Releases the orphan slots of the given actors on the next frame, once their construction scripts have finished. */
	static void ReleaseOrphansNextFrame(TArray<TWeakObjectPtr<AActor>>&& Actors)
	{
		if (Actors.IsEmpty())
		{
			return;
		}
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Actors = MoveTemp(Actors)](float)
		{
			int32 Cleared = 0;
			// One listing per world for the whole batch.
			TMap<UWorld*, FTerCutoutWriterIndex> Writers;
			for (const TWeakObjectPtr<AActor>& Weak : Actors)
			{
				AActor* Actor = Weak.Get();
				UWorld* World = Actor ? Actor->GetWorld() : nullptr;
				if (Actor && IsEditorWorld(World))
				{
					FTerCutoutWriterIndex* Index = Writers.Find(World);
					if (!Index)
					{
						Index = &Writers.Add(World, BuildWriterIndex(World));
					}
					Cleared += UTerCutoutComponent::ReleaseOrphanSlots(Actor, Index);
				}
			}
			if (Cleared > 0)
			{
				UE_LOG(LogTer, Log, TEXT("TerCutout: released %d slot(s) left by cutouts that no longer exist."), Cleared);
				FEditorSupportDelegates::RedrawAllViewports.Broadcast();
			}
			return false;
		}));
	}

	static void ReleaseOrphansInWorldNextFrame(const UWorld* World)
	{
		if (!World)
		{
			return;
		}
		TArray<TWeakObjectPtr<AActor>> Actors;
		for (TActorIterator<AActor> It(const_cast<UWorld*>(World)); It; ++It)
		{
			Actors.Add(*It);
		}
		ReleaseOrphansNextFrame(MoveTemp(Actors));
	}

	/** Runs ReleaseOrphanSlots after a Blueprint compile and when actors load or a map opens in the editor. */
	static FDelayedAutoRegisterHelper RegisterOrphanRelease(EDelayedRegisterRunPhase::EndOfEngineInit, []
	{
		if (!GIsEditor)
		{
			return;
		}
		FCoreUObjectDelegates::OnObjectsReinstanced.AddLambda([](const FCoreUObjectDelegates::FReplacementObjectMap& Replaced)
		{
			TArray<TWeakObjectPtr<AActor>> Actors;
			for (const auto& Pair : Replaced)
			{
				AActor* Actor = Cast<AActor>(Pair.Value);
				if (Actor && IsEditorWorld(Actor->GetWorld()))
				{
					Actors.Add(Actor);
				}
			}
			ReleaseOrphansNextFrame(MoveTemp(Actors));
		});
		FWorldDelegates::OnPostWorldInitialization.AddLambda([](UWorld* World, const UWorld::InitializationValues)
		{
			if (World && World->WorldType == EWorldType::Editor && World->PersistentLevel)
			{
				// World Partition cells loaded in the editor.
				World->PersistentLevel->OnLoadedActorAddedToLevelPostEvent.AddLambda([](const TArray<AActor*>& Loaded)
				{
					TArray<TWeakObjectPtr<AActor>> Actors(Loaded);
					ReleaseOrphansNextFrame(MoveTemp(Actors));
				});
			}
		});
		FEditorDelegates::OnMapOpened.AddLambda([](const FString&, bool)
		{
			if (GEditor)
			{
				ReleaseOrphansInWorldNextFrame(GEditor->GetEditorWorldContext().World());
			}
		});
	});

	static FAutoConsoleCommandWithWorld CleanOrphansCommand(
		TEXT("Ter.Cutout.CleanOrphans"),
		TEXT("Clears cutout slots whose cutout is not loaded (deleted cutouts, renamed ones before stable ids). Load every cell whose cutouts should stay first."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (GEditor && !IsEditorWorld(World))
			{
				World = GEditor->GetEditorWorldContext().World();
			}
			if (!IsEditorWorld(World))
			{
				return;
			}
			const FScopedTransaction Transaction(NSLOCTEXT("TerCutout", "CleanOrphans", "Clean Orphan Cutout Slots"));
			const int32 Cleared = UTerCutoutComponent::ReleaseAllOrphanSlots(World);
			UE_LOG(LogTer, Display, TEXT("Ter.Cutout.CleanOrphans: cleared %d slot(s)."), Cleared);
		}));
#endif
}

UTerCutoutComponent::UTerCutoutComponent()
{
	// Ticks only to draw the debug shape, so the tick stays off until Show Debug Shape turns it on.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	bTickInEditor = true;

	// Hard references so cooked builds carry the fill meshes and the default fill material.
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> Fill(TEXT("/Game/MapAssets/Decal/Cutout/MI_TerCutoutCap_Brick"));
	CapSphereMesh = Sphere.Get();
	CapBoxMesh = Cube.Get();
	CapMaterial = Fill.Get();
}

void UTerCutoutComponent::OnRegister()
{
	Super::OnRegister();
	if (const AActor* Owner = GetOwner())
	{
		TerCutout::MakeActorId(Owner->GetPathName(), OwnerActorIdLow, OwnerActorIdHigh);
	}
#if WITH_EDITOR
	// A cutout added in a Blueprint has no Apply button (the editor hides CallInEditor on component templates), and the
	// construction script recreates it and the meshes it cut on every rebuild. So it applies itself in editor worlds,
	// with an id taken from its path that stays the same across rebuilds and does not claim a second slot.
	const UWorld* World = GetWorld();
	if (World && World->IsEditorWorld() && !World->IsGameWorld() && !HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
		&& (CreationMethod == EComponentCreationMethod::SimpleConstructionScript || CreationMethod == EComponentCreationMethod::UserConstructionScript))
	{
		// The SCS node guid survives renaming the component in the Blueprint; the path did not, so a renamed cutout used to
		// lose its slots. Slots written under the old path id are still recognised (LegacyCutoutId) and rewritten.
		LegacyCutoutId = TerCutout::MakeId(GetPathName());
		const FGuid ScsGuid = TerCutout::FindScsGuid(this);
		BaseCutoutId = ScsGuid.IsValid() ? TerCutout::MakeId(GetOwner()->GetPathName() + ScsGuid.ToString()) : LegacyCutoutId;
		// Settled on the next frame, after the instance's saved values are in and synced with the Blueprint. The baseline
		// is not taken here: a component recreated by a Blueprint compile registers before its saved baseline is copied
		// back, so taking it now would adopt the changed settings and keep the old id.
		UpdateBlueprintId(false);
		bPendingApply = true;
	}
	if (World && World->IsEditorWorld() && !World->IsGameWorld() && GEngine && !HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
		&& !ActorMovedHandle.IsValid())
	{
		ActorMovedHandle = GEngine->OnActorMoved().AddUObject(this, &UTerCutoutComponent::OnActorMoved);
	}
#endif
	// Other actors may still be loading; apply or build the fill on the next frame.
	ScheduleCapRebuild();
	UpdateDebugTick();
}

void UTerCutoutComponent::SetShowDebugShape(bool bShow)
{
	bShowDebugShape = bShow;
	UpdateDebugTick();
}

void UTerCutoutComponent::UpdateDebugTick()
{
#if ENABLE_DRAW_DEBUG
	SetComponentTickEnabled(bShowDebugShape);
#endif
}

void UTerCutoutComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bShowDebugShape)
	{
		DrawDebugShape();
	}
}

void UTerCutoutComponent::DrawDebugShape() const
{
#if ENABLE_DRAW_DEBUG
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const TArray<FVector3f>* EdgePoints = Shape == ETerCutoutShape::Mesh && CutterMesh ? &TerCutout::GetDebugEdges(CutterMesh) : nullptr;
	if (EdgePoints && EdgePoints->Num() > 0)
	{
		// Every edge of the cutter mesh, in one batch (a dense mesh has thousands).
		ULineBatchComponent* LineBatcher = World->GetLineBatcher(UWorld::ELineBatcherType::World);
		if (!LineBatcher || World->GetNetMode() == NM_DedicatedServer)
		{
			return;
		}
		static TArray<FBatchedLine> Lines;
		Lines.Reset(EdgePoints->Num() / 2);
		const FTransform& Transform = GetComponentTransform();
		const FLinearColor Color(DebugShapeColor);
		for (int32 Index = 0; Index + 1 < EdgePoints->Num(); Index += 2)
		{
			Lines.Emplace(Transform.TransformPosition(FVector((*EdgePoints)[Index])), Transform.TransformPosition(FVector((*EdgePoints)[Index + 1])),
				Color, LineBatcher->DefaultLifeTime, 1.0f, SDPG_World);
		}
		LineBatcher->DrawLines(Lines);
		return;
	}
	const FVector Center = GetShapeCenter();
	const FQuat Rotation = GetComponentQuat();
	const FVector E = GetScaledExtent();
	if (Shape != ETerCutoutShape::Sphere)
	{
		// Box, and the box of a cutter mesh whose vertices are not readable.
		DrawDebugBox(World, Center, E, Rotation, DebugShapeColor, false, -1.0f, SDPG_World, 1.5f);
		return;
	}
	// Ellipsoid: one ring per axis plane.
	constexpr int32 Segments = 32;
	const FVector Axes[3] = { FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector };
	for (int32 Plane = 0; Plane < 3; ++Plane)
	{
		const FVector& U = Axes[Plane];
		const FVector& V = Axes[(Plane + 1) % 3];
		FVector Previous = Center + Rotation.RotateVector(U * E);
		for (int32 Index = 1; Index <= Segments; ++Index)
		{
			const double Angle = UE_TWO_PI * Index / Segments;
			const FVector Point = Center + Rotation.RotateVector((U * FMath::Cos(Angle) + V * FMath::Sin(Angle)) * E);
			DrawDebugLine(World, Previous, Point, DebugShapeColor, false, -1.0f, SDPG_World, 1.5f);
			Previous = Point;
		}
	}
#endif
}

void UTerCutoutComponent::OnUnregister()
{
	if (PendingCapRebuild.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PendingCapRebuild);
		PendingCapRebuild.Reset();
	}
#if WITH_EDITOR
	if (ActorMovedHandle.IsValid())
	{
		if (GEngine)
		{
			GEngine->OnActorMoved().Remove(ActorMovedHandle);
		}
		ActorMovedHandle.Reset();
	}
#endif
	DestroyCaps();
	Super::OnUnregister();
}

#if WITH_EDITOR
void UTerCutoutComponent::OnActorMoved(AActor* MovedActor)
{
	// Fired once a move finishes, after a Blueprint owner reran its construction script (the recreated cutout gets this
	// too, and its carried-over LastAppliedBounds lets it release the meshes it left).
	if (MovedActor && MovedActor == GetOwner() && IsRegistered())
	{
		ApplyCutout();
	}
}

void UTerCutoutComponent::PostEditComponentMove(bool bFinished)
{
	Super::PostEditComponentMove(bFinished);
	if (bFinished)
	{
		ApplyCutout();
	}
}
#endif

void UTerCutoutComponent::ScheduleCapRebuild()
{
	if (HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) || !GetWorld() || PendingCapRebuild.IsValid())
	{
		return;
	}
	TWeakObjectPtr<UTerCutoutComponent> WeakThis(this);
	PendingCapRebuild = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis](float)
	{
		if (UTerCutoutComponent* Self = WeakThis.Get())
		{
			Self->PendingCapRebuild.Reset();
			const bool bApply = Self->bPendingApply;
			Self->bPendingApply = false;
			if (Self->IsRegistered())
			{
				if (bApply)
				{
#if WITH_EDITOR
					// A Blueprint cutout follows its Blueprint: instance values are replaced by the template's, and changed
					// settings give it a new id (its old slots are still found through the writer key and rewritten).
					if (Self->BaseCutoutId != 0)
					{
						if (Self->SyncFromBlueprint())
						{
							UE_LOG(LogTer, Display, TEXT("%s: instance values replaced by the Blueprint's (edit the cutout in its Blueprint)."), *GetPathNameSafe(Self));
						}
						Self->UpdateBlueprintId(true);
					}
#endif
					Self->ApplyCutout();
				}
				else
				{
					Self->RebuildCaps();
				}
			}
		}
		return false;
	}));
}

void UTerCutoutComponent::DestroyCaps()
{
	const UWorld* World = GetWorld();
	const bool bTearingDown = !World || World->bIsTearingDown;
	for (UStaticMeshComponent* Cap : Caps)
	{
		if (IsValid(Cap) && !bTearingDown)
		{
			Cap->DestroyComponent();
		}
	}
	Caps.Reset();
}

void UTerCutoutComponent::RebuildCaps()
{
	DestroyCaps();
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!bFillCut || !World || !Owner || !LastAppliedBounds.IsValid || CutoutId == 0)
	{
		return;
	}
	// A baked shape fills with its field's surface (same shape as the hole); the source mesh only before the first apply.
	UStaticMesh* ShapeMesh = Shape == ETerCutoutShape::Mesh ? (ShapeCapMesh ? ShapeCapMesh.Get() : CutterMesh.Get())
		: Shape == ETerCutoutShape::Box ? CapBoxMesh.Get() : CapSphereMesh.Get();
	if (!ShapeMesh)
	{
		return;
	}
	// The analytic shapes use engine meshes of radius / half size 50; a cutter mesh uses the component transform as is.
	const FTransform CapTransform = Shape == ETerCutoutShape::Mesh
		? GetComponentTransform()
		: FTransform(GetComponentQuat(), GetComponentLocation(), GetScaledExtent() / 50.0);

	const UTerDecalSettings* Settings = GetDefault<UTerDecalSettings>();
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || (bOnlyOwnerComponents && Actor != Owner))
		{
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
		for (UStaticMeshComponent* Target : Meshes)
		{
			// Instanced meshes share one box for every instance, so they get no fill.
			if (!Target || !Target->GetStaticMesh() || Target->IsA<UInstancedStaticMeshComponent>() || Target->ComponentHasTag(TerCutout::CapTag)
				|| Target->ComponentHasTag(TerCutoutCollision::ProxyTag) || IsExcluded(Target))
			{
				continue;
			}
			const FBox LocalBox = Target->GetStaticMesh()->GetBoundingBox();
			if (!LocalBox.TransformBy(Target->GetComponentTransform()).Intersect(LastAppliedBounds) || FindOwnSlot(Target) == INDEX_NONE)
			{
				continue;
			}
			bool bCapable = false;
			for (int32 Index = 0; Index < Target->GetNumMaterials() && !bCapable; ++Index)
			{
				bCapable = Settings->IsCutoutCapable(Target->GetMaterial(Index));
			}
			if (!bCapable)
			{
				continue;
			}

			UStaticMeshComponent* Cap = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient | RF_TextExportTransient | RF_DuplicateTransient);
			Cap->SetMobility(EComponentMobility::Movable);
			Cap->SetStaticMesh(ShapeMesh);
			Cap->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Cap->SetCanEverAffectNavigation(false);
			Cap->SetCastShadow(false);
			// The distance field is the whole cutter shape, not the part the material keeps, so it would darken DFAO.
			Cap->bAffectDistanceFieldLighting = false;
			Cap->ComponentTags.Add(TerCutout::CapTag);
			// Not attached: a movable cap cannot attach to a static cutout (the attach failed with a warning every rebuild),
			// and a cap hanging off a construction script component got caught up in its teardown. Placed in world space
			// before registering; a move re-applies the cutout, which rebuilds the caps.
			Cap->SetRelativeTransform(CapTransform);
			Cap->RegisterComponent();
			for (int32 Index = 0; Index < Cap->GetNumMaterials(); ++Index)
			{
				Cap->SetMaterial(Index, CapMaterial);
			}
			// The other cutout in the mesh being cut cuts the fill as well, so where two holes overlap only the outline of
			// their union is filled. This cutout's own slot is left out: the fill is the surface of its own hole.
			const int32 OtherSlot = 1 - FindOwnSlot(Target);
			const int32 OtherBase = TerCutout::SlotBase(OtherSlot);
			for (int32 Offset = 0; Offset < FloatsPerCutout; Offset += 4)
			{
				Cap->SetCustomPrimitiveDataVector4(Offset, FVector4(TerCutout::ReadFloat(Target, OtherBase + Offset), TerCutout::ReadFloat(Target, OtherBase + Offset + 1),
					TerCutout::ReadFloat(Target, OtherBase + Offset + 2), TerCutout::ReadFloat(Target, OtherBase + Offset + 3)));
			}
			Cap->SetCustomPrimitiveDataVector4(InsetDataIndex, FVector4(TerCutout::ReadFloat(Target, InsetDataIndex + OtherSlot), 0.0, 0.0, 0.0));
			// The box of the mesh being cut: MM_TerCutoutCap keeps only the part of the shape inside it.
			const FTransform& TargetTransform = Target->GetComponentTransform();
			const FVector Center = TargetTransform.TransformPosition(LocalBox.GetCenter());
			const FQuat Rotation = TargetTransform.GetRotation();
			const FVector TargetExtent = (LocalBox.GetExtent() * TargetTransform.GetScale3D()).GetAbs();
			Cap->SetCustomPrimitiveDataVector4(TerCutout::CapBoxDataIndex, FVector4(Center.X, Center.Y, Center.Z, 0.0));
			Cap->SetCustomPrimitiveDataVector4(TerCutout::CapBoxDataIndex + 4, FVector4(Rotation.X, Rotation.Y, Rotation.Z, Rotation.W));
			Cap->SetCustomPrimitiveDataVector4(TerCutout::CapBoxDataIndex + 8, FVector4(TargetExtent.X, TargetExtent.Y, TargetExtent.Z, 0.0));
			Caps.Add(Cap);
		}
	}
}

void UTerCutoutComponent::PostInitProperties()
{
	Super::PostInitProperties();
	if (CutoutId == 0 && !HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		AssignNewId();
	}
}

void UTerCutoutComponent::PostDuplicate(bool bDuplicateForPIE)
{
	Super::PostDuplicate(bDuplicateForPIE);
	if (!bDuplicateForPIE)
	{
		// A copy is a new cutout: it must not claim the original's slots.
		AssignNewId();
		LastAppliedBounds = FBox(ForceInit);
	}
}

void UTerCutoutComponent::AssignNewId()
{
	// Stored as a float in custom primitive data, so keep it exactly representable.
	CutoutId = FMath::RandRange(1, (1 << 23) - 1);
}

int32 UTerCutoutComponent::MakeDefinitionHash() const
{
	// The fill settings are left out: they do not change what the slots hold.
	const FString Key = FString::Printf(TEXT("%d|%s|%s|%g|%d|%s|%d|%s"), static_cast<int32>(Shape), *Extent.ToString(),
		*GetPathNameSafe(CutterMesh), HoleInset, bOnlyOwnerComponents ? 1 : 0, *ExcludeTag.ToString(), bCutCollision ? 1 : 0,
		*GetRelativeTransform().ToString());
	return TerCutout::MakeId(Key);
}

void UTerCutoutComponent::UpdateBlueprintId(bool bTakeBaseline)
{
	if (BaseCutoutId == 0)
	{
		return;
	}
	// No Modify: opening a map must not dirty it. A changed id rewrites the slots, and that marks the cut meshes dirty.
	const int32 Hash = MakeDefinitionHash();
	if (BaselineDefinitionHash == 0)
	{
		if (!bTakeBaseline)
		{
			CutoutId = BaseCutoutId;
			return;
		}
		BaselineDefinitionHash = Hash;
	}
	CutoutId = Hash == BaselineDefinitionHash ? BaseCutoutId : TerCutout::MakeId(FString::Printf(TEXT("%d:%d"), BaseCutoutId, Hash));
}

bool UTerCutoutComponent::OwnsSlot(const UPrimitiveComponent* Target, int32 Slot) const
{
	const int32 Base = TerCutout::SlotBase(Slot);
	if (TerCutout::ReadFloat(Target, Base + 3) <= 0.5f)
	{
		return false;
	}
	if (OwnsId(FMath::RoundToInt(TerCutout::ReadFloat(Target, Base + 11))))
	{
		return true;
	}
	// Written by this cutout under an id it no longer has (its settings changed since).
	const int32 Key = FMath::RoundToInt(TerCutout::ReadFloat(Target, WriterKeyDataIndex + Slot));
	return Key != 0 && Key == GetStableKey()
		&& FMath::RoundToInt(TerCutout::ReadFloat(Target, WriterActorDataIndex + Slot)) == OwnerActorIdLow
		&& FMath::RoundToInt(TerCutout::ReadFloat(Target, WriterActorDataIndex + SlotsPerMesh + Slot)) == OwnerActorIdHigh;
}

#if WITH_EDITOR
bool UTerCutoutComponent::SyncFromBlueprint()
{
	// Only SCS cutouts: a construction script may set its own components' values on purpose.
	const UTerCutoutComponent* Template = Cast<UTerCutoutComponent>(GetArchetype());
	if (CreationMethod != EComponentCreationMethod::SimpleConstructionScript || !Template || Template->HasAnyFlags(RF_ClassDefaultObject))
	{
		return false;
	}
	bool bChanged = false;
	auto Sync = [&bChanged](auto& Mine, const auto& Theirs)
	{
		if (!(Mine == Theirs))
		{
			Mine = Theirs;
			bChanged = true;
		}
	};
	Sync(Shape, Template->Shape);
	Sync(Extent, Template->Extent);
	Sync(CutterMesh, Template->CutterMesh);
	Sync(HoleInset, Template->HoleInset);
	Sync(bOnlyOwnerComponents, Template->bOnlyOwnerComponents);
	Sync(ExcludeTag, Template->ExcludeTag);
	Sync(bFillCut, Template->bFillCut);
	Sync(CapMaterial, Template->CapMaterial);
	Sync(bCutCollision, Template->bCutCollision);
	// The root's relative transform is the actor's own placement.
	const AActor* Owner = GetOwner();
	if (Owner && Owner->GetRootComponent() != this && !GetRelativeTransform().Equals(Template->GetRelativeTransform(), 1.e-3))
	{
		SetRelativeTransform(Template->GetRelativeTransform());
		bChanged = true;
	}
	return bChanged;
}
#endif

FVector UTerCutoutComponent::GetScaledExtent() const
{
	const FVector Local = Shape == ETerCutoutShape::Mesh ? TerCutoutShapes::GetShapeLocalBox(CutterMesh).GetExtent() : Extent;
	return (Local * GetComponentTransform().GetScale3D()).GetAbs();
}

FVector UTerCutoutComponent::GetShapeCenter() const
{
	return Shape == ETerCutoutShape::Mesh
		? GetComponentTransform().TransformPosition(TerCutoutShapes::GetShapeLocalBox(CutterMesh).GetCenter())
		: GetComponentLocation();
}

FBox UTerCutoutComponent::GetWorldBounds() const
{
	const FVector E = GetScaledExtent();
	const FTransform Rigid(GetComponentQuat(), GetShapeCenter());
	return FBox(-E, E).TransformBy(Rigid);
}

void UTerCutoutComponent::ApplyCutout()
{
	UpdateTargets(false);
}

void UTerCutoutComponent::ClearCutout()
{
	UpdateTargets(true);
}

void UTerCutoutComponent::WriteSlot(UPrimitiveComponent* Target, int32 Slot) const
{
	const int32 Base = TerCutout::SlotBase(Slot);
	const FVector Center = GetShapeCenter();
	const FQuat Rotation = GetComponentQuat();
	const FVector E = GetScaledExtent();
	// Shape code: 1 sphere, 2 box, 3 + atlas slot for a mesh.
	float ShapeCode = static_cast<float>(Shape);
	if (Shape == ETerCutoutShape::Mesh)
	{
		ShapeCode = 3.0f + static_cast<float>(FMath::Max(0, TerCutoutShapes::FindShapeSlot(CutterMesh)));
	}
	Target->SetDefaultCustomPrimitiveDataVector4(Base + 0, FVector4(Center.X, Center.Y, Center.Z, ShapeCode));
	Target->SetDefaultCustomPrimitiveDataVector4(Base + 4, FVector4(Rotation.X, Rotation.Y, Rotation.Z, Rotation.W));
	Target->SetDefaultCustomPrimitiveDataVector4(Base + 8, FVector4(E.X, E.Y, E.Z, static_cast<float>(CutoutId)));
	Target->SetDefaultCustomPrimitiveDataFloat(InsetDataIndex + Slot, HoleInset);
	Target->SetDefaultCustomPrimitiveDataFloat(CollisionDataIndex + Slot, bCutCollision ? 1.0f : 0.0f);
	Target->SetDefaultCustomPrimitiveDataFloat(SameActorDataIndex + Slot, Target->GetOwner() == GetOwner() ? 1.0f : 0.0f);
	// Who wrote the slot, so it can be found again after the id changes and released once its cutout is gone.
	Target->SetDefaultCustomPrimitiveDataFloat(WriterActorDataIndex + Slot, static_cast<float>(OwnerActorIdLow));
	Target->SetDefaultCustomPrimitiveDataFloat(WriterActorDataIndex + SlotsPerMesh + Slot, static_cast<float>(OwnerActorIdHigh));
	Target->SetDefaultCustomPrimitiveDataFloat(WriterKeyDataIndex + Slot, static_cast<float>(GetStableKey()));
}

void UTerCutoutComponent::ClearSlot(UPrimitiveComponent* Target, int32 Slot)
{
	const int32 Base = TerCutout::SlotBase(Slot);
	for (int32 Offset = 0; Offset < FloatsPerCutout; Offset += 4)
	{
		Target->SetDefaultCustomPrimitiveDataVector4(Base + Offset, FVector4(0, 0, 0, 0));
	}
	if (Target->GetDefaultCustomPrimitiveData().Data.IsValidIndex(InsetDataIndex + Slot))
	{
		Target->SetDefaultCustomPrimitiveDataFloat(InsetDataIndex + Slot, 0.0f);
	}
	if (Target->GetDefaultCustomPrimitiveData().Data.IsValidIndex(CollisionDataIndex + Slot))
	{
		Target->SetDefaultCustomPrimitiveDataFloat(CollisionDataIndex + Slot, 0.0f);
	}
	for (const int32 Index : { SameActorDataIndex + Slot, WriterActorDataIndex + Slot, WriterActorDataIndex + SlotsPerMesh + Slot, WriterKeyDataIndex + Slot })
	{
		if (Target->GetDefaultCustomPrimitiveData().Data.IsValidIndex(Index))
		{
			Target->SetDefaultCustomPrimitiveDataFloat(Index, 0.0f);
		}
	}
}

int32 UTerCutoutComponent::FindOwnSlot(const UPrimitiveComponent* Target) const
{
	for (int32 Slot = 0; Slot < SlotsPerMesh; ++Slot)
	{
		if (OwnsSlot(Target, Slot))
		{
			return Slot;
		}
	}
	return INDEX_NONE;
}

int32 UTerCutoutComponent::FindFreeSlot(const UPrimitiveComponent* Target)
{
	for (int32 Slot = 0; Slot < SlotsPerMesh; ++Slot)
	{
		if (TerCutout::ReadFloat(Target, TerCutout::SlotBase(Slot) + 3) <= 0.5f)
		{
			return Slot;
		}
	}
	return INDEX_NONE;
}

bool UTerCutoutComponent::IsExcluded(const UPrimitiveComponent* Target) const
{
	if (ExcludeTag.IsNone())
	{
		return false;
	}
	const AActor* TargetOwner = Target->GetOwner();
	return Target->ComponentHasTag(ExcludeTag) || (TargetOwner && TargetOwner->ActorHasTag(ExcludeTag));
}

bool UTerCutoutComponent::HasAnyCutout(const UPrimitiveComponent* Target)
{
	for (int32 Slot = 0; Slot < SlotsPerMesh; ++Slot)
	{
		if (TerCutout::ReadFloat(Target, TerCutout::SlotBase(Slot) + 3) > 0.5f)
		{
			return true;
		}
	}
	return false;
}

int32 UTerCutoutComponent::ReleaseSlotsWhere(AActor* Actor, TFunctionRef<bool(const UPrimitiveComponent*, int32, int32)> ShouldRelease)
{
	int32 Cleared = 0;
	TArray<UPrimitiveComponent*> Changed;
	TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
	for (UStaticMeshComponent* Target : Meshes)
	{
		if (!Target || Target->ComponentHasTag(TerCutout::CapTag) || Target->ComponentHasTag(TerCutoutCollision::ProxyTag))
		{
			continue;
		}
		bool bChanged = false;
		for (int32 Slot = 0; Slot < SlotsPerMesh; ++Slot)
		{
			const int32 Base = TerCutout::SlotBase(Slot);
			if (TerCutout::ReadFloat(Target, Base + 3) <= 0.5f
				|| !ShouldRelease(Target, Slot, FMath::RoundToInt(TerCutout::ReadFloat(Target, Base + 11))))
			{
				continue;
			}
			if (!bChanged)
			{
				Target->Modify();
				bChanged = true;
			}
			ClearSlot(Target, Slot);
			++Cleared;
		}
		if (bChanged)
		{
			if (!HasAnyCutout(Target))
			{
				RestoreMaterials(Target);
				RestoreDistanceField(Target);
			}
#if WITH_EDITOR
			TerCutoutCollision::Update(Target);
#endif
			Changed.Add(Target);
		}
	}
	RefreshOtherCaps(Changed, nullptr);
	return Cleared;
}

void UTerCutoutComponent::RefreshOtherCaps(const TArray<UPrimitiveComponent*>& Targets, const UTerCutoutComponent* Except)
{
	if (Targets.IsEmpty())
	{
		return;
	}
	// The cutouts still holding a slot in a changed mesh: their fill there copies that mesh's slots.
	TSet<int32> Ids;
	for (const UPrimitiveComponent* Target : Targets)
	{
		for (int32 Slot = 0; Slot < SlotsPerMesh; ++Slot)
		{
			const int32 Id = FMath::RoundToInt(TerCutout::ReadFloat(Target, TerCutout::SlotBase(Slot) + 11));
			if (Id != 0)
			{
				Ids.Add(Id);
			}
		}
	}
	if (Ids.IsEmpty())
	{
		return;
	}
	const UWorld* World = Targets[0]->GetWorld();
	for (TObjectIterator<UTerCutoutComponent> It; It; ++It)
	{
		UTerCutoutComponent* Other = *It;
		if (Other != Except && Other->bFillCut && Other->GetWorld() == World && Other->IsRegistered()
			&& (Ids.Contains(Other->CutoutId) || (Other->LegacyCutoutId != 0 && Ids.Contains(Other->LegacyCutoutId))
				|| (Other->BaseCutoutId != 0 && Ids.Contains(Other->BaseCutoutId))))
		{
			Other->ScheduleCapRebuild();
		}
	}
}

int32 UTerCutoutComponent::ReleaseOrphanSlots(AActor* Actor, const FTerCutoutWriterIndex* Writers)
{
	if (!IsValid(Actor))
	{
		return 0;
	}
	auto HeldByCutoutOf = [](const AActor* Writer, const UPrimitiveComponent* Target, int32 Slot)
	{
		TInlineComponentArray<UTerCutoutComponent*> Cutouts(Writer);
		for (const UTerCutoutComponent* Cutout : Cutouts)
		{
			if (Cutout && Cutout->IsRegistered() && Cutout->OwnsSlot(Target, Slot))
			{
				return true;
			}
		}
		return false;
	};
	return ReleaseSlotsWhere(Actor, [Actor, Writers, &HeldByCutoutOf](const UPrimitiveComponent* Target, int32 Slot, int32)
	{
		// A slot the actor's own cutouts wrote: their cutout lives in this actor, so if none of them holds it, it is gone.
		if (TerCutout::ReadFloat(Target, SameActorDataIndex + Slot) > 0.5f)
		{
			return !HeldByCutoutOf(Actor, Target, Slot);
		}
		// Another actor's: only once that actor is known to be deleted, or is loaded and none of its cutouts holds the slot.
		// A slot written before the writer was recorded is left alone (its cutout may just not be loaded).
		const int32 Low = FMath::RoundToInt(TerCutout::ReadFloat(Target, WriterActorDataIndex + Slot));
		if (!Writers || !Writers->bComplete || Low == 0)
		{
			return false;
		}
		const uint64 Key = FTerCutoutWriterIndex::Key(Low, FMath::RoundToInt(TerCutout::ReadFloat(Target, WriterActorDataIndex + SlotsPerMesh + Slot)));
		if (!Writers->Known.Contains(Key))
		{
			return true;
		}
		AActor* const* Writer = Writers->Loaded.Find(Key);
		return Writer && IsValid(*Writer) && !HeldByCutoutOf(*Writer, Target, Slot);
	});
}

int32 UTerCutoutComponent::ReleaseAllOrphanSlots(UWorld* World)
{
	if (!World)
	{
		return 0;
	}
	TSet<int32> Live;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		TInlineComponentArray<UTerCutoutComponent*> Cutouts(*It);
		for (const UTerCutoutComponent* Cutout : Cutouts)
		{
			// Not the legacy id: every loaded cutout already moved the slots it still cuts to its current id on register,
			// so a slot left with a legacy id is one its cutout no longer reaches.
			if (Cutout && Cutout->IsRegistered())
			{
				Live.Add(Cutout->CutoutId);
			}
		}
	}
	int32 Cleared = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
#if WITH_EDITOR
		// HLOD meshes are baked from the source meshes: rebuild HLOD instead.
		if (It->IsA<AWorldPartitionHLOD>())
		{
			continue;
		}
#endif
		Cleared += ReleaseSlotsWhere(*It, [&Live](const UPrimitiveComponent*, int32, int32 Id) { return !Live.Contains(Id); });
	}
#if WITH_EDITOR
	if (Cleared > 0)
	{
		FEditorSupportDelegates::RedrawAllViewports.Broadcast();
	}
#endif
	return Cleared;
}

void UTerCutoutComponent::SwapToCutoutMaterials(UPrimitiveComponent* Target)
{
#if WITH_EDITOR
	const UTerDecalSettings* Settings = GetDefault<UTerDecalSettings>();
	for (int32 Index = 0; Index < Target->GetNumMaterials(); ++Index)
	{
		UMaterialInterface* Current = Target->GetMaterial(Index);
		if (!Current || TerCutout::IsVariant(Current) || !Settings->IsCutoutCapable(Current))
		{
			continue;
		}
		if (UMaterialInterface* Variant = TerCutout::GetOrCreateVariant(Current))
		{
			Target->SetMaterial(Index, Variant);
		}
	}
#endif
}

void UTerCutoutComponent::RestoreMaterials(UPrimitiveComponent* Target)
{
#if WITH_EDITOR
	const UStaticMeshComponent* MeshComponent = Cast<UStaticMeshComponent>(Target);
	const UStaticMesh* Mesh = MeshComponent ? MeshComponent->GetStaticMesh() : nullptr;
	for (int32 Index = 0; Index < Target->GetNumMaterials(); ++Index)
	{
		UMaterialInterface* Current = Target->GetMaterial(Index);
		if (!TerCutout::IsVariant(Current))
		{
			continue;
		}
		UMaterialInterface* Original = Cast<UMaterialInstance>(Current)->Parent;
		// Original was the mesh's own material: drop the override instead of pinning it.
		const bool bMeshDefault = Mesh && Mesh->GetMaterial(Index) == Original;
		Target->SetMaterial(Index, bMeshDefault ? nullptr : Original);
	}
#endif
}

void UTerCutoutComponent::DisableDistanceField(UPrimitiveComponent* Target)
{
	// A mesh distance field is built from the geometry and knows nothing of the cut, so DFAO would still see the
	// removed part. The cut mesh leaves distance field lighting entirely (its uncut part included).
	if (Target->bAffectDistanceFieldLighting)
	{
		Target->SetAffectDistanceFieldLighting(false);
		Target->ComponentTags.AddUnique(TerCutout::DistanceFieldOffTag);
	}
}

void UTerCutoutComponent::RestoreDistanceField(UPrimitiveComponent* Target)
{
	// Only meshes this system turned off: a mesh the user set to off stays off.
	if (Target->ComponentTags.Remove(TerCutout::DistanceFieldOffTag) > 0)
	{
		Target->SetAffectDistanceFieldLighting(true);
	}
}

void UTerCutoutComponent::UpdateTargets(bool bClearOnly)
{
	UWorld* World = GetWorld();
	// A cutout the construction script just destroyed must not touch meshes: its replacement owns the slots now.
	if (!World || CutoutId == 0 || IsBeingDestroyed() || !IsRegistered())
	{
		return;
	}
#if WITH_EDITOR
	if (!bClearOnly && Shape == ETerCutoutShape::Mesh)
	{
		if (!CutterMesh)
		{
			UE_LOG(LogTer, Warning, TEXT("%s: Shape is Mesh but Cutter Mesh is empty."), *GetPathNameSafe(this));
			return;
		}
		// Registers and bakes the mesh the first time it is used.
		TerCutoutShapes::EnsureShape(CutterMesh);
		ShapeCapMesh = TerCutoutShapes::GetCapMesh(CutterMesh);
	}
#endif

	const FBox NewBounds = GetWorldBounds();
	FBox SearchBounds = bClearOnly ? FBox(ForceInit) : NewBounds;
	if (LastAppliedBounds.IsValid)
	{
		SearchBounds += LastAppliedBounds;
	}
	if (!SearchBounds.IsValid)
	{
		return;
	}

	// What WriteSlot would store for this cutout. A target that already holds exactly this (the usual case when a level
	// is opened: the saved cut is re-applied by the Blueprint cutouts on register) is left untouched. Touching it calls
	// Modify(), which dirties the target's package: every house near a cutout showed as changed after just opening the map.
	float Desired[12];
	{
		const FVector Center = GetShapeCenter();
		const FQuat Rotation = GetComponentQuat();
		const FVector E = GetScaledExtent();
		float ShapeCode = static_cast<float>(Shape);
		if (Shape == ETerCutoutShape::Mesh)
		{
			ShapeCode = 3.0f + static_cast<float>(FMath::Max(0, TerCutoutShapes::FindShapeSlot(CutterMesh)));
		}
		const float Values[12] = { float(Center.X), float(Center.Y), float(Center.Z), ShapeCode,
			float(Rotation.X), float(Rotation.Y), float(Rotation.Z), float(Rotation.W),
			float(E.X), float(E.Y), float(E.Z), static_cast<float>(CutoutId) };
		FMemory::Memcpy(Desired, Values, sizeof(Desired));
	}
	auto SlotMatches = [&](const UPrimitiveComponent* Target, int32 Slot)
	{
		const int32 Base = TerCutout::SlotBase(Slot);
		for (int32 Index = 0; Index < 12; ++Index)
		{
			if (!FMath::IsNearlyEqual(TerCutout::ReadFloat(Target, Base + Index), Desired[Index], 1.e-3f))
			{
				return false;
			}
		}
		return FMath::IsNearlyEqual(TerCutout::ReadFloat(Target, InsetDataIndex + Slot), HoleInset, 1.e-4f)
			&& (TerCutout::ReadFloat(Target, CollisionDataIndex + Slot) > 0.5f) == bCutCollision
			&& (TerCutout::ReadFloat(Target, SameActorDataIndex + Slot) > 0.5f) == (Target->GetOwner() == GetOwner());
	};
	// Same test SwapToCutoutMaterials uses before it swaps a slot.
	auto NeedsMaterialSwap = [](const UPrimitiveComponent* Target)
	{
#if WITH_EDITOR
		const UTerDecalSettings* Settings = GetDefault<UTerDecalSettings>();
		for (int32 Index = 0; Index < Target->GetNumMaterials(); ++Index)
		{
			const UMaterialInterface* Current = Target->GetMaterial(Index);
			if (Current && !TerCutout::IsVariant(Current) && Settings->IsCutoutCapable(Current))
			{
				return true;
			}
		}
#endif
		return false;
	};

	auto CollisionUpToDate = [](const UStaticMeshComponent* Target)
	{
#if WITH_EDITOR
		return TerCutoutCollision::IsUpToDate(Target);
#else
		return true;
#endif
	};
	auto UpdateCollision = [](UStaticMeshComponent* Target)
	{
#if WITH_EDITOR
		TerCutoutCollision::Update(Target);
#endif
	};

	int32 Applied = 0, Released = 0, Full = 0, Unchanged = 0;
	TArray<UPrimitiveComponent*> Changed;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor)
		{
			continue;
		}
		// Meshes this cutout must not cut are still visited, so a slot it wrote before (Only Owner Components turned on
		// later, a power drop cut before it was tagged) is released instead of staying forever.
		const bool bForeign = bOnlyOwnerComponents && Actor != GetOwner();
#if WITH_EDITOR
		// A shanty house merges repeated pieces into instanced components, which cannot hold one piece's cut. Rerunning its
		// construction script leaves the pieces this cutout reaches as components again (a cutout inside the house is
		// already counted when the house builds, and rerunning would destroy this component).
		if (!bClearOnly && !bForeign && Actor != GetOwner() && !World->IsGameWorld())
		{
			if (ATerShantyHouse* House = Cast<ATerShantyHouse>(Actor); House && House->HasInstancedPieceIn(NewBounds))
			{
				House->RerunConstructionScripts();
			}
		}
#endif
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
		for (UStaticMeshComponent* Target : Meshes)
		{
			// Fill meshes of any cutout are never cut themselves (their custom data holds the fill box). House power drops
			// are skipped too: the house construction script rebuilds them on every load without cut data, so cutting them
			// rewrote (and dirtied) every house whose drop wire passed through one of its cutouts each time a map opened.
			// Instanced house pieces are rebuilt on every load as well; the pieces a cutout reaches are never instanced.
			if (!Target || !Target->GetStaticMesh() || Target->ComponentHasTag(TerCutout::CapTag)
				|| Target->ComponentHasTag(TerCutoutCollision::ProxyTag) || ATerShantyHouse::IsInstancedPieceComponent(Target)
				|| !Target->Bounds.GetBox().Intersect(SearchBounds))
			{
				continue;
			}
			int32 Slot = FindOwnSlot(Target);
			const bool bNeverCut = bForeign || Target->ComponentHasTag(TerCutout::PowerDropTag);
			if (bNeverCut && Slot == INDEX_NONE)
			{
				continue;
			}
			// An excluded mesh is treated as not overlapping, so a slot it already holds is released.
			const bool bOverlaps = !bClearOnly && !bNeverCut && !IsExcluded(Target) && Target->Bounds.GetBox().Intersect(NewBounds);

			if (bOverlaps)
			{
				if (Slot == INDEX_NONE)
				{
					Slot = FindFreeSlot(Target);
				}
				if (Slot == INDEX_NONE)
				{
					++Full;
					continue;
				}
				if (SlotMatches(Target, Slot) && !NeedsMaterialSwap(Target) && !Target->bAffectDistanceFieldLighting && CollisionUpToDate(Target))
				{
					++Unchanged;
					continue;
				}
				Target->Modify();
				WriteSlot(Target, Slot);
				SwapToCutoutMaterials(Target);
				DisableDistanceField(Target);
				UpdateCollision(Target);
				Changed.Add(Target);
				++Applied;
			}
			else if (Slot != INDEX_NONE)
			{
				Target->Modify();
				ClearSlot(Target, Slot);
				if (!HasAnyCutout(Target))
				{
					RestoreMaterials(Target);
					RestoreDistanceField(Target);
				}
				// The other slot may still cut collision: the collision mesh is rebuilt from what is left.
				UpdateCollision(Target);
				Changed.Add(Target);
				++Released;
			}
		}
	}

	LastAppliedBounds = bClearOnly ? FBox(ForceInit) : NewBounds;
	RebuildCaps();
	RefreshOtherCaps(Changed, this);
#if WITH_EDITOR
	// The apply often runs a frame after the edit that caused it; a non-realtime viewport would keep showing the old
	// cut until something else made it redraw.
	if ((Applied > 0 || Released > 0) && !World->IsGameWorld())
	{
		FEditorSupportDelegates::RedrawAllViewports.Broadcast();
	}
#endif
	if (Full > 0)
	{
		UE_LOG(LogTer, Warning, TEXT("%s: %d mesh(es) already hold %d cutouts and were skipped."), *GetPathNameSafe(this), Full, SlotsPerMesh);
	}
	UE_LOG(LogTer, Verbose, TEXT("%s: applied %d, released %d, already applied %d."), *GetPathNameSafe(this), Applied, Released, Unchanged);
}

#if WITH_EDITOR
void UTerCutoutComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	// Debug drawing options do not change the cut.
	const FName Property = PropertyChangedEvent.GetMemberPropertyName();
	if (Property == GET_MEMBER_NAME_CHECKED(UTerCutoutComponent, bShowDebugShape) || Property == GET_MEMBER_NAME_CHECKED(UTerCutoutComponent, DebugShapeColor))
	{
		UpdateDebugTick();
		return;
	}
	if (PropertyChangedEvent.ChangeType != EPropertyChangeType::Interactive)
	{
		// Next frame, not here: on a Blueprint cutout Super just reran the owner's construction script, so this object is
		// the destroyed copy (its replacement applies itself from OnRegister), and the engine is still looping over the
		// Blueprint's instances. Applying here (atlas rebake, package saves, other actors' meshes) crashed that loop.
		bPendingApply = true;
		ScheduleCapRebuild();
	}
}
#endif
