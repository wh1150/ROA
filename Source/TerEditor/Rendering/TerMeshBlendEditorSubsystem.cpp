// Copyright Epic Games, Inc. All Rights Reserved.

#include "TerMeshBlendEditorSubsystem.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "LandscapeComponent.h"
#include "Map/TerShantyHouse.h"
#include "Rendering/TerCustomStencil.h"
#include "Rendering/TerMeshBlendColoring.h"
#include "Rendering/TerMeshBlendVolume.h"
#include "ScopedTransaction.h"

namespace TerMeshBlendEditorPrivate
{
	static FBox ResolveWorldBounds(UPrimitiveComponent* Component)
	{
		if (!Component)
		{
			return FBox(ForceInit);
		}
		const FBox CachedBox = Component->Bounds.GetBox();
		if (CachedBox.IsValid && !Component->Bounds.BoxExtent.IsNearlyZero())
		{
			return CachedBox;
		}
		return Component->CalcBounds(Component->GetComponentTransform()).GetBox();
	}

	static FName GetSizeTagName(ETerMeshBlendSize Size)
	{
		switch (Size)
		{
		case ETerMeshBlendSize::Small:      return TerMeshBlend::TagSmall;
		case ETerMeshBlendSize::Medium:     return TerMeshBlend::TagMedium;
		case ETerMeshBlendSize::Large:      return TerMeshBlend::TagLarge;
		case ETerMeshBlendSize::ExtraLarge: return TerMeshBlend::TagExtraLarge;
		default:                            return TerMeshBlend::TagMedium;
		}
	}

	static bool IsBlendSizeTag(FName Tag)
	{
		return Tag == TerMeshBlend::TagSmall
			|| Tag == TerMeshBlend::TagMedium
			|| Tag == TerMeshBlend::TagLarge
			|| Tag == TerMeshBlend::TagXLarge
			|| Tag == TerMeshBlend::TagExtraLarge;
	}

	static bool IsSupportedBlendComponent(const UPrimitiveComponent* Component)
	{
		return Component->IsA<UStaticMeshComponent>()
			|| Component->IsA<USkeletalMeshComponent>()
			|| Component->IsA<ULandscapeComponent>();
	}

	static const UTerMeshBlendAssetUserData* FindAssetUserData(const UPrimitiveComponent* Component)
	{
		if (const UStaticMeshComponent* StaticMeshComp = Cast<UStaticMeshComponent>(Component))
		{
			if (UStaticMesh* StaticMesh = StaticMeshComp->GetStaticMesh())
			{
				return Cast<UTerMeshBlendAssetUserData>(
					StaticMesh->GetAssetUserDataOfClass(UTerMeshBlendAssetUserData::StaticClass()));
			}
		}
		return nullptr;
	}

	static void ApplyBlendStencil(UPrimitiveComponent* Component, int32 NewStencil, bool bEnableCustomDepth)
	{
		if (!Component)
		{
			return;
		}
		const bool bCurrentlyEnabled = Component->bRenderCustomDepth != 0;
		const int32 CurrentStencil = Component->CustomDepthStencilValue;
		if (bCurrentlyEnabled == bEnableCustomDepth && CurrentStencil == NewStencil)
		{
			return;
		}
		Component->Modify();
		Component->SetCustomDepthStencilValue(NewStencil);
		Component->SetRenderCustomDepth(bEnableCustomDepth);
	}
}

void UTerMeshBlendEditorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ATerMeshBlendVolume::OnBakeVolumeRequested.BindUObject(this, &UTerMeshBlendEditorSubsystem::HandleBakeVolumeRequested);
	ATerMeshBlendVolume::OnClearVolumeRequested.BindUObject(this, &UTerMeshBlendEditorSubsystem::HandleClearVolumeRequested);
}

void UTerMeshBlendEditorSubsystem::Deinitialize()
{
	ATerMeshBlendVolume::OnBakeVolumeRequested.Unbind();
	ATerMeshBlendVolume::OnClearVolumeRequested.Unbind();
	Super::Deinitialize();
}

void UTerMeshBlendEditorSubsystem::HandleBakeVolumeRequested(ATerMeshBlendVolume* Volume)
{
	BakeVolume(Volume);
}

void UTerMeshBlendEditorSubsystem::HandleClearVolumeRequested(ATerMeshBlendVolume* Volume)
{
	ClearVolume(Volume);
}

FTerMeshBlendBakeReport UTerMeshBlendEditorSubsystem::BakeVolume(ATerMeshBlendVolume* Volume)
{
	TArray<ATerMeshBlendVolume*> List;
	if (IsValid(Volume))
	{
		List.Add(Volume);
	}
	return BakeVolumes(List);
}

FTerMeshBlendBakeReport UTerMeshBlendEditorSubsystem::BakeVolumes(const TArray<ATerMeshBlendVolume*>& Volumes)
{
	using namespace TerMeshBlendEditorPrivate;

	FTerMeshBlendBakeReport Report;
	TArray<ATerMeshBlendVolume*> ActiveVolumes;
	UWorld* TargetWorld = nullptr;

	for (ATerMeshBlendVolume* Vol : Volumes)
	{
		if (!IsValid(Vol) || !Vol->bEnabled || !Vol->GetWorld())
		{
			continue;
		}
		if (!TargetWorld)
		{
			TargetWorld = Vol->GetWorld();
		}
		if (Vol->GetWorld() == TargetWorld)
		{
			ActiveVolumes.AddUnique(Vol);
		}
	}

	if (!TargetWorld || ActiveVolumes.IsEmpty())
	{
		return Report;
	}

	ActiveVolumes.Sort([](const ATerMeshBlendVolume& A, const ATerMeshBlendVolume& B)
	{
		return A.Priority > B.Priority;
	});

	Report.VolumeCount = ActiveVolumes.Num();

	const FScopedTransaction Transaction(NSLOCTEXT("TerMeshBlend", "BakeVolumes", "Bake MeshBlend Stencils"));

	// First split any ATerShantyHouse overlapping a volume configured for ISM bucketing.
	bool bAnySplitRequested = false;
	for (const ATerMeshBlendVolume* Vol : ActiveVolumes)
	{
		if (Vol->bSplitInstancedMeshes)
		{
			bAnySplitRequested = true;
			break;
		}
	}

	if (bAnySplitRequested)
	{
		for (TActorIterator<ATerShantyHouse> It(TargetWorld); It; ++It)
		{
			ATerShantyHouse* House = *It;
			if (!IsValid(House) || !House->bUseInstancing || House->bSplitInstancingForMeshBlend)
			{
				continue;
			}
			const FBox HouseBounds = House->GetComponentsBoundingBox(true);
			if (!HouseBounds.IsValid)
			{
				continue;
			}
			const bool bHitsSplitVolume = ActiveVolumes.ContainsByPredicate([&](const ATerMeshBlendVolume* Vol)
			{
				return Vol->bSplitInstancedMeshes && Vol->IntersectsBox(HouseBounds);
			});
			if (bHitsSplitVolume)
			{
				House->Modify();
				House->bSplitInstancingForMeshBlend = true;
				House->Rebuild();
				++Report.SplitHouses;
			}
		}
	}

	struct FCandidateComponent
	{
		UPrimitiveComponent* Component = nullptr;
		ETerMeshBlendSize Size = ETerMeshBlendSize::Medium;
		bool bIsLandscape = false;
	};

	TArray<FCandidateComponent> Candidates;
	TArray<FTerMeshBlendColoringNode> ColoringNodes;

	for (TActorIterator<AActor> ActorIt(TargetWorld); ActorIt; ++ActorIt)
	{
		AActor* Actor = *ActorIt;
		if (!IsValid(Actor) || Actor->IsA<ATerMeshBlendVolume>() || Actor->IsA<APawn>())
		{
			continue;
		}

		TOptional<ETerMeshBlendSize> ActorTagSize;
		bool bActorExcluded = false;
		TerMeshBlend::TryParseTags(Actor->Tags, ActorTagSize, bActorExcluded);

		TInlineComponentArray<UPrimitiveComponent*> Primitives(Actor);
		for (UPrimitiveComponent* Comp : Primitives)
		{
			if (!IsValid(Comp) || !IsSupportedBlendComponent(Comp))
			{
				continue;
			}
			if (!Comp->IsVisible() || Comp->bHiddenInGame || !Comp->bRenderInMainPass)
			{
				continue;
			}

			const FBox WorldBox = ResolveWorldBounds(Comp);
			if (!WorldBox.IsValid)
			{
				continue;
			}

			// Pick highest-priority intersecting volume.
			const ATerMeshBlendVolume* BestVolume = nullptr;
			for (const ATerMeshBlendVolume* Vol : ActiveVolumes)
			{
				if (Vol->IntersectsBox(WorldBox))
				{
					BestVolume = Vol;
					break;
				}
			}
			if (!BestVolume)
			{
				continue;
			}

			// Preserve components actively owned by another CustomDepth/Stencil system.
			if (Comp->bRenderCustomDepth && !TerCustomStencil::IsMeshBlendStencil(Comp->CustomDepthStencilValue))
			{
				++Report.SkippedComponents;
				continue;
			}

			const bool bIsLandscape = Comp->IsA<ULandscapeComponent>();
			if (bIsLandscape && !BestVolume->bIncludeLandscape)
			{
				++Report.SkippedComponents;
				continue;
			}

			TOptional<ETerMeshBlendSize> CompTagSize;
			bool bCompExcluded = false;
			TerMeshBlend::TryParseTags(Comp->ComponentTags, CompTagSize, bCompExcluded);

			const UTerMeshBlendAssetUserData* AssetData = FindAssetUserData(Comp);
			const bool bAssetExcluded = AssetData ? AssetData->bExcludeFromBlend : false;

			if (bActorExcluded || bCompExcluded || bAssetExcluded)
			{
				if (Comp->bRenderCustomDepth && TerCustomStencil::IsMeshBlendStencil(Comp->CustomDepthStencilValue))
				{
					ApplyBlendStencil(Comp, TerCustomStencil::None, false);
				}
				++Report.SkippedComponents;
				continue;
			}

			ETerMeshBlendSize ResolvedSize = BestVolume->DefaultBlendSize;
			if (CompTagSize.IsSet())
			{
				ResolvedSize = CompTagSize.GetValue();
			}
			else if (ActorTagSize.IsSet())
			{
				ResolvedSize = ActorTagSize.GetValue();
			}
			else if (AssetData)
			{
				ResolvedSize = AssetData->BlendSize;
			}

			FCandidateComponent& Candidate = Candidates.AddDefaulted_GetRef();
			Candidate.Component = Comp;
			Candidate.Size = ResolvedSize;
			Candidate.bIsLandscape = bIsLandscape;

			FTerMeshBlendColoringNode& Node = ColoringNodes.AddDefaulted_GetRef();
			Node.WorldBounds = WorldBox;
			Node.PaddingCm = FMath::Max(BestVolume->AdjacencyPaddingCm, TerMeshBlend::GetDefaultWidthCm(ResolvedSize));
			Node.bIsFixed = bIsLandscape;
			Node.FixedColor = bIsLandscape ? TerCustomStencil::LandscapeBlendId : 0;
		}
	}

	if (Candidates.IsEmpty())
	{
		return Report;
	}

	const FTerMeshBlendColoringResult Coloring = TerMeshBlend::AssignMeshBlendIds(
		ColoringNodes,
		TerCustomStencil::MeshBlendFirstObjectId,
		TerCustomStencil::MeshBlendIdMax);

	Report.ConflictCount = Coloring.ConflictCount;

	for (int32 i = 0; i < Candidates.Num(); ++i)
	{
		const FCandidateComponent& Candidate = Candidates[i];
		const int32 MeshId = Coloring.AssignedColors[i];
		const int32 StencilValue = TerCustomStencil::EncodeMeshBlendStencil(static_cast<int32>(Candidate.Size), MeshId);
		if (StencilValue == TerCustomStencil::None)
		{
			++Report.SkippedComponents;
			continue;
		}

		ApplyBlendStencil(Candidate.Component, StencilValue, true);
		++Report.AssignedComponents;
		if (Candidate.bIsLandscape)
		{
			++Report.LandscapeComponents;
		}
	}

	return Report;
}

int32 UTerMeshBlendEditorSubsystem::ClearVolume(ATerMeshBlendVolume* Volume)
{
	using namespace TerMeshBlendEditorPrivate;

	if (!IsValid(Volume) || !Volume->GetWorld())
	{
		return 0;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("TerMeshBlend", "ClearVolume", "Clear Volume MeshBlend Stencils"));
	int32 ClearedCount = 0;

	for (TActorIterator<AActor> ActorIt(Volume->GetWorld()); ActorIt; ++ActorIt)
	{
		AActor* Actor = *ActorIt;
		if (!IsValid(Actor) || Actor->IsA<ATerMeshBlendVolume>())
		{
			continue;
		}

		TInlineComponentArray<UPrimitiveComponent*> Primitives(Actor);
		for (UPrimitiveComponent* Comp : Primitives)
		{
			if (!IsValid(Comp) || !Comp->bRenderCustomDepth)
			{
				continue;
			}
			if (!TerCustomStencil::IsMeshBlendStencil(Comp->CustomDepthStencilValue))
			{
				continue;
			}
			const FBox WorldBox = ResolveWorldBounds(Comp);
			if (Volume->IntersectsBox(WorldBox))
			{
				ApplyBlendStencil(Comp, TerCustomStencil::None, false);
				++ClearedCount;
			}
		}
	}

	return ClearedCount;
}

int32 UTerMeshBlendEditorSubsystem::ClearAllLoadedMeshBlendStencils(UWorld* World)
{
	using namespace TerMeshBlendEditorPrivate;

	if (!World)
	{
		return 0;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("TerMeshBlend", "ClearAll", "Clear All MeshBlend Stencils"));
	int32 ClearedCount = 0;

	for (TActorIterator<AActor> ActorIt(World); ActorIt; ++ActorIt)
	{
		AActor* Actor = *ActorIt;
		if (!IsValid(Actor))
		{
			continue;
		}
		TInlineComponentArray<UPrimitiveComponent*> Primitives(Actor);
		for (UPrimitiveComponent* Comp : Primitives)
		{
			if (IsValid(Comp) && Comp->bRenderCustomDepth && TerCustomStencil::IsMeshBlendStencil(Comp->CustomDepthStencilValue))
			{
				ApplyBlendStencil(Comp, TerCustomStencil::None, false);
				++ClearedCount;
			}
		}
	}

	return ClearedCount;
}

int32 UTerMeshBlendEditorSubsystem::SetSelectedActorsBlendSize(ETerMeshBlendSize BlendSize)
{
	using namespace TerMeshBlendEditorPrivate;

	if (!GEditor)
	{
		return 0;
	}

	USelection* Selection = GEditor->GetSelectedActors();
	if (!Selection)
	{
		return 0;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("TerMeshBlend", "SetBlendSize", "Set MeshBlend Size Tag"));
	const FName TargetTag = GetSizeTagName(BlendSize);
	int32 ModifiedCount = 0;

	for (FSelectionIterator It(*Selection); It; ++It)
	{
		AActor* Actor = Cast<AActor>(*It);
		if (!IsValid(Actor) || Actor->IsA<ATerMeshBlendVolume>())
		{
			continue;
		}
		Actor->Modify();
		Actor->Tags.RemoveAll([](const FName& Tag)
		{
			return IsBlendSizeTag(Tag) || Tag == TerMeshBlend::TagExclude;
		});
		Actor->Tags.AddUnique(TargetTag);
		++ModifiedCount;
	}

	return ModifiedCount;
}

int32 UTerMeshBlendEditorSubsystem::ExcludeSelectedActors()
{
	using namespace TerMeshBlendEditorPrivate;

	if (!GEditor)
	{
		return 0;
	}

	USelection* Selection = GEditor->GetSelectedActors();
	if (!Selection)
	{
		return 0;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("TerMeshBlend", "ExcludeActors", "Exclude Actors from MeshBlend"));
	int32 ModifiedCount = 0;

	for (FSelectionIterator It(*Selection); It; ++It)
	{
		AActor* Actor = Cast<AActor>(*It);
		if (!IsValid(Actor) || Actor->IsA<ATerMeshBlendVolume>())
		{
			continue;
		}
		Actor->Modify();
		Actor->Tags.RemoveAll([](const FName& Tag)
		{
			return IsBlendSizeTag(Tag) || Tag == TerMeshBlend::TagExclude;
		});
		Actor->Tags.AddUnique(TerMeshBlend::TagExclude);
		++ModifiedCount;
	}

	return ModifiedCount;
}

int32 UTerMeshBlendEditorSubsystem::ClearSelectedActorsBlendTags()
{
	using namespace TerMeshBlendEditorPrivate;

	if (!GEditor)
	{
		return 0;
	}

	USelection* Selection = GEditor->GetSelectedActors();
	if (!Selection)
	{
		return 0;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("TerMeshBlend", "ClearBlendTags", "Clear MeshBlend Tags"));
	int32 ModifiedCount = 0;

	for (FSelectionIterator It(*Selection); It; ++It)
	{
		AActor* Actor = Cast<AActor>(*It);
		if (!IsValid(Actor))
		{
			continue;
		}
		const bool bHasAny = Actor->Tags.ContainsByPredicate([](const FName& Tag)
		{
			return IsBlendSizeTag(Tag) || Tag == TerMeshBlend::TagExclude;
		});
		if (!bHasAny)
		{
			continue;
		}
		Actor->Modify();
		Actor->Tags.RemoveAll([](const FName& Tag)
		{
			return IsBlendSizeTag(Tag) || Tag == TerMeshBlend::TagExclude;
		});
		++ModifiedCount;
	}

	return ModifiedCount;
}
