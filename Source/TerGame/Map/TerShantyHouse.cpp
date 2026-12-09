// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerShantyHouse.h"
#include "Map/TerSlumUtilities.h"
#include "Map/TerCutoutComponent.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/CullDistanceVolume.h"
#include "EngineUtils.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UnrealType.h"
#include "UObject/UObjectIterator.h"
#include "UObject/Package.h"

namespace TerShanty
{
	static const FName GeneratedTag(TEXT("TerShantyGenerated"));
	static const FName PieceTag(TEXT("ShantyPiece"));
	static const FName InstancedPieceTag(TEXT("ShantyInstancedPiece"));
	static const FName GroupTag(TEXT("ShantyPieceGroup"));
	static const FName BoundsTag(TEXT("ShantyBounds"));
	static const FName DoorTag(TEXT("ShantyDoor"));
	static const FName WireTag(TEXT("ShantyDropWire"));

	static FBox GetLocalBounds(const UBoxComponent& Box)
	{
		const FVector Center = Box.GetRelativeLocation();
		const FVector Extent = Box.GetUnscaledBoxExtent();
		return FBox(Center - Extent, Center + Extent);
	}

	static bool IsLayoutComponent(const UActorComponent& Component)
	{
		return Component.ComponentHasTag(PieceTag) || Component.ComponentHasTag(BoundsTag) ||
			Component.ComponentHasTag(DoorTag) || Component.ComponentHasTag(WireTag);
	}

	static bool IsAttachedToRoot(const USCS_Node& Node, const USceneComponent* Root)
	{
		return Root && Node.bIsParentComponentNative && Node.ParentComponentOrVariableName == Root->GetFName() && Node.AttachToName.IsNone();
	}
}

bool ATerShantyHouse::GetBlueprintLayout(TSubclassOf<ATerShantyHouse> HouseClass, FBox& OutBounds, FVector2D& OutFront,
	FVector& OutDoor, FVector& OutWire, TArray<FTerShantyPiece>* OutPieces)
{
	const ATerShantyHouse* Defaults = HouseClass.GetDefaultObject();
	UBlueprintGeneratedClass* GeneratedClass = Cast<UBlueprintGeneratedClass>(HouseClass.Get());
	if (!Defaults || !Defaults->bUseBlueprintPieces || !GeneratedClass)
	{
		return false;
	}

	const UBoxComponent* Bounds = nullptr;
	const UArrowComponent* Door = nullptr;
	const USceneComponent* Wire = nullptr;
	FTransform DoorTransform;
	FTransform WireTransform;
	bool bValid = true;
	TArray<FTerShantyPiece> Pieces;
	UBlueprintGeneratedClass::ForEachGeneratedClassInHierarchy(GeneratedClass, [&](const UBlueprintGeneratedClass* Class)
	{
		const USimpleConstructionScript* Script = Class->SimpleConstructionScript;
		if (!Script)
		{
			return true;
		}
		for (USCS_Node* Node : Script->GetAllNodes())
		{
			const USceneComponent* Component = Cast<USceneComponent>(Node->GetActualComponentTemplate(GeneratedClass));
			if (!Component)
			{
				continue;
			}
			const bool bPiece = Component->ComponentHasTag(TerShanty::PieceTag);
			const bool bBounds = Component->ComponentHasTag(TerShanty::BoundsTag);
			const bool bDoor = Component->ComponentHasTag(TerShanty::DoorTag);
			const bool bWire = Component->ComponentHasTag(TerShanty::WireTag);
			if (!(bPiece || bBounds || bDoor || bWire))
			{
				continue;
			}
			FTransform LayoutTransform = Component->GetRelativeTransform();
			if (!Script->GetRootNodes().Contains(Node) || !TerShanty::IsAttachedToRoot(*Node, Defaults->Root))
			{
				const USCS_Node* Parent = Node->AttachToName.IsNone() ? Script->FindParentNode(Node) : nullptr;
				const USceneComponent* Group = Parent ? Cast<USceneComponent>(Parent->GetActualComponentTemplate(GeneratedClass)) : nullptr;
				if (!Group || !Group->ComponentHasTag(TerShanty::GroupTag) || !TerShanty::IsAttachedToRoot(*Parent, Defaults->Root))
				{
					bValid = false;
					return false;
				}
				if (!bPiece || OutPieces)
				{
					LayoutTransform *= Group->GetRelativeTransform();
				}
			}
			if (bBounds)
			{
				bValid &= !Bounds;
				Bounds = Cast<UBoxComponent>(Component);
			}
			if (bDoor)
			{
				bValid &= !Door;
				Door = Cast<UArrowComponent>(Component);
				DoorTransform = LayoutTransform;
			}
			if (bWire)
			{
				bValid &= !Wire;
				Wire = Component;
				WireTransform = LayoutTransform;
			}
			if (bPiece && OutPieces)
			{
				if (const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Component); Mesh && Mesh->GetStaticMesh())
				{
					FTerShantyPiece& Piece = Pieces.AddDefaulted_GetRef();
					Piece.Mesh = Mesh->GetStaticMesh();
					Piece.Transform = LayoutTransform;
					Piece.Materials = Mesh->OverrideMaterials;
				}
			}
		}
		return bValid;
	});
	if (!bValid || !Bounds || !Door || !Wire)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: Blueprint shanty layout requires unique bounds, door and wire markers; layout components attach to Root or a shanty group."), *GetNameSafe(GeneratedClass));
		return false;
	}

	OutBounds = TerShanty::GetLocalBounds(*Bounds);
	const FVector Direction = DoorTransform.GetRotation().GetForwardVector();
	OutFront = FVector2D(Direction.X, Direction.Y).GetSafeNormal();
	if (OutFront.IsNearlyZero())
	{
		OutFront = FVector2D(1, 0);
	}
	OutDoor = DoorTransform.GetLocation();
	OutWire = WireTransform.GetLocation();
	if (OutPieces)
	{
		*OutPieces = MoveTemp(Pieces);
	}
	return true;
}

ATerShantyHouse::ATerShantyHouse()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

void ATerShantyHouse::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// Only Rebuild (the Build button) builds. The construction script has just recreated every authored piece: give them
	// the house settings again and remove the ones the last build merged into the saved instanced components.
	RemoveInstancedAuthoredPieces();
	UpdateAuthoredPieces(false);
}

void ATerShantyHouse::PreInitializeComponents()
{
	Super::PreInitializeComponents();
	if (!bUseBlueprintPieces || !HasAnyFlags(RF_WasLoaded) || !Root)
	{
		return;
	}
	const bool bHasBounds = FindComponentByTag(UBoxComponent::StaticClass(), TerShanty::BoundsTag) != nullptr;
	if (bHasBounds && FindComponentByTag(USceneComponent::StaticClass(), TerShanty::GroupTag))
	{
		return;
	}

	// Cooked levels can load an older actor package without running its construction script.
	// Restore authored layout components and attachments added since the level was saved.
	UBlueprintGeneratedClass* GeneratedClass = Cast<UBlueprintGeneratedClass>(GetClass());
	FBox Bounds;
	FVector2D Front;
	FVector Door, Wire;
	if (!GeneratedClass || !GetBlueprintLayout(GetClass(), Bounds, Front, Door, Wire))
	{
		return;
	}

	bool bRestoredLayout = false;
	UBlueprintGeneratedClass::ForEachGeneratedClassInHierarchy(GeneratedClass, [&](const UBlueprintGeneratedClass* Class)
	{
		if (USimpleConstructionScript* Script = Class->SimpleConstructionScript)
		{
			for (USCS_Node* Node : Script->GetRootNodes())
			{
				const UActorComponent* Template = Node->GetActualComponentTemplate(GeneratedClass);
				if (Template && Template->ComponentHasTag(TerShanty::GroupTag))
				{
					const FName GroupName = Node->GetVariableName();
					USceneComponent* Group = FindObjectFast<USceneComponent>(this, GroupName);
					if (!Group)
					{
						// ExecuteNodeOnActor would also recreate children already serialized in the level.
						Group = CastChecked<USceneComponent>(CreateComponentFromTemplate(const_cast<UActorComponent*>(Template), GroupName));
						Group->CreationMethod = EComponentCreationMethod::SimpleConstructionScript;
						Group->SetNetAddressable();
						Group->SetupAttachment(Root);
						if (const FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(GeneratedClass, GroupName))
						{
							Property->SetObjectPropertyValue_InContainer(this, Group);
						}
						Group->RegisterComponent();
						bRestoredLayout = true;
					}
					for (USCS_Node* Child : Node->GetChildNodes())
					{
						if (USceneComponent* Piece = FindObjectFast<USceneComponent>(this, Child->GetVariableName()))
						{
							if (Piece->GetAttachParent() != Group)
							{
								Piece->AttachToComponent(Group, FAttachmentTransformRules::KeepRelativeTransform);
								bRestoredLayout = true;
							}
						}
						else
						{
							Child->ExecuteNodeOnActor(this, Group, nullptr, nullptr, false);
							bRestoredLayout = true;
						}
					}
				}
				else if (Template && TerShanty::IsLayoutComponent(*Template) && !FindObjectFast<UActorComponent>(this, Node->GetVariableName()))
				{
					Node->ExecuteNodeOnActor(this, Root, nullptr, nullptr, false);
					bRestoredLayout = true;
				}
			}
		}
		return true;
	});
	if (bRestoredLayout)
	{
		Rebuild();
	}
}

void ATerShantyHouse::Rebuild()
{
#if WITH_EDITOR
	const UWorld* World = GetWorld();
	if (World && !World->IsGameWorld())
	{
		Modify();
		if (InstancedPieceNames.Num() > 0)
		{
			// With the list empty, construction leaves every authored piece in place for the build to group again.
			ClearGeneratedPieces();
			InstancedPieceNames.Reset();
			RerunConstructionScripts();
		}
	}
#endif
	BuildAll();
}

void ATerShantyHouse::BuildAll()
{
	ClearGeneratedPieces();
	InstancedPieceNames.Reset();
	UpdateAuthoredPieces(true);
	BuildHouse();
	TerSlumUtilities::RefreshHousePowerDrop(this);
}

void ATerShantyHouse::RemoveInstancedAuthoredPieces()
{
	if (InstancedPieceNames.IsEmpty())
	{
		return;
	}
#if WITH_EDITOR
	// Destroying components calls Modify() on the house; a load must leave a clean package clean.
	const UWorld* World = GetWorld();
	UPackage* Package = GetPackage();
	const bool bRestoreClean = World && !World->IsGameWorld() && Package && !Package->IsDirty();
	ON_SCOPE_EXIT { if (bRestoreClean) { Package->SetDirtyFlag(false); } };
#endif
	TInlineComponentArray<UStaticMeshComponent*> Components(this);
	for (UStaticMeshComponent* Component : Components)
	{
		if (Component->ComponentHasTag(TerShanty::PieceTag) && !Component->IsA<UInstancedStaticMeshComponent>()
			&& InstancedPieceNames.Contains(Component->GetFName()))
		{
			Component->DestroyComponent();
		}
	}
}

bool ATerShantyHouse::UsesAuthoredPieces() const
{
	if (!bUseBlueprintPieces || HouseType != GetClass()->GetDefaultObject<ATerShantyHouse>()->HouseType)
	{
		return false;
	}
	FBox Bounds;
	FVector2D Front;
	FVector Door, Wire;
	return GetBlueprintLayout(GetClass(), Bounds, Front, Door, Wire);
}

void ATerShantyHouse::UpdateAuthoredPieces(bool bInstance)
{
	if (!bUseBlueprintPieces)
	{
		return;
	}
	const bool bActive = UsesAuthoredPieces();
	TInlineComponentArray<UStaticMeshComponent*> Components(this);
	for (UStaticMeshComponent* Component : Components)
	{
		if (!Component->ComponentHasTag(TerShanty::PieceTag))
		{
			continue;
		}
		const UStaticMeshComponent* Template = CastChecked<UStaticMeshComponent>(Component->GetArchetype());
		FTransform Transform = Component->GetRelativeTransform();
		if (const USceneComponent* Group = Component->GetAttachParent(); Group && Group->ComponentHasTag(TerShanty::GroupTag))
		{
			Transform *= Group->GetRelativeTransform();
		}
		const bool bSmall = IsSmallPiece(Component->GetStaticMesh(), Transform);
		const bool bCollide = bActive && (!bSmall || bSmallPiecesCollide);
		Component->SetVisibility(bActive && Template->GetVisibleFlag());
		Component->SetCollisionEnabled(bCollide ? Template->GetCollisionEnabled() : ECollisionEnabled::NoCollision);
		Component->SetCanEverAffectNavigation(bCollide && Template->CanEverAffectNavigation());
		Component->SetCastShadow(bCastShadow);
		const float Cull = bSmall && CullDistance > 0.f ? FMath::Min(CullDistance, SmallPieceCullDistance)
			: bSmall ? SmallPieceCullDistance : CullDistance;
		Component->SetCullDistance(Cull);
	}
	if (bInstance && bActive && bUseInstancing && !bSplitInstancingForMeshBlend)
	{
		InstanceAuthoredPieces();
	}
}

namespace TerShanty
{
	static void SetupPiece(ATerShantyHouse* House, UStaticMeshComponent* C, UStaticMesh* Mesh, TConstArrayView<UMaterialInterface*> Materials, bool bSmall);

	/** World box of a piece, the same way for a component and for one instance, so both sides of a cutout check agree. */
	static FBox GetPieceWorldBox(const UStaticMesh& Mesh, const FTransform& WorldTransform)
	{
		return Mesh.GetBounds().TransformBy(WorldTransform).GetBox();
	}
}

void ATerShantyHouse::InstanceAuthoredPieces()
{
	UWorld* World = GetWorld();
	// The Blueprint editor keeps the pieces as components so they can still be selected and edited.
	if (!World || World->WorldType == EWorldType::EditorPreview || IsTemplate() || !Root)
	{
		return;
	}

	// A cutout writes its shape into one component's custom data and swaps that component's materials, so the pieces
	// it can reach stay separate components.
	TArray<FBox, TInlineAllocator<8>> CutoutBounds;
	for (TObjectIterator<UTerCutoutComponent> It; It; ++It)
	{
		const UTerCutoutComponent* Cutout = *It;
		if (Cutout->GetWorld() == World && Cutout->IsRegistered() && !Cutout->IsTemplate()
			&& (!Cutout->bOnlyOwnerComponents || Cutout->GetOwner() == this))
		{
			CutoutBounds.Add(Cutout->GetWorldBounds());
		}
	}

	// The engine sizes a cull distance volume's distance by the whole component, and a group's bounds span the house,
	// so the distance each piece had on its own is applied per instance instead.
	TArray<const ACullDistanceVolume*, TInlineAllocator<4>> CullVolumes;
	for (TActorIterator<ACullDistanceVolume> It(World); It; ++It)
	{
		if (It->bEnabled && It->CullDistances.Num() > 0 && It->GetBrushComponent())
		{
			CullVolumes.Add(*It);
		}
	}
	auto GetPieceCullDistance = [&CullVolumes](const UStaticMeshComponent& Piece, const UStaticMesh& Mesh, const FTransform& WorldTransform)
	{
		float Distance = Piece.LDMaxDrawDistance;
		if (Piece.Mobility != EComponentMobility::Static || !Piece.bAllowCullDistanceVolume)
		{
			return Distance;
		}
		const float Size = Mesh.GetBounds().TransformBy(WorldTransform).SphereRadius * 2.f;
		for (const ACullDistanceVolume* Volume : CullVolumes)
		{
			if (!Volume->EncompassesPoint(WorldTransform.GetLocation()))
			{
				continue;
			}
			float Error = FLT_MAX;
			float VolumeDistance = 0.f;
			for (const FCullDistanceSizePair& Pair : Volume->CullDistances)
			{
				if (FMath::Abs(Size - Pair.Size) < Error)
				{
					Error = FMath::Abs(Size - Pair.Size);
					VolumeDistance = Pair.CullDistance;
				}
			}
			Distance = Distance > 0.f ? FMath::Min(Distance, VolumeDistance) : VolumeDistance;
		}
		return Distance;
	};

	struct FGroup
	{
		float CullDistance = 0.f;
		TArray<UStaticMeshComponent*> Pieces;
		TArray<FTransform> Transforms;
	};
	TMap<FString, FGroup> Groups;
	const FTransform RootTransform = Root->GetComponentTransform();
	TInlineComponentArray<UStaticMeshComponent*> Components(this);
	for (UStaticMeshComponent* Component : Components)
	{
		UStaticMesh* Mesh = Component->GetStaticMesh();
		if (!Mesh || !Component->ComponentHasTag(TerShanty::PieceTag) || Component->IsA<UInstancedStaticMeshComponent>()
			|| !Component->GetVisibleFlag() || Component->GetNumChildrenComponents() > 0)
		{
			continue;
		}
		const FTransform& WorldTransform = Component->GetComponentTransform();
		const FTransform Transform = WorldTransform.GetRelativeTransform(RootTransform);
		if (Transform.GetDeterminant() < 0.f
			|| Component->GetDefaultCustomPrimitiveData().Data.ContainsByPredicate([](float Value) { return Value != 0.f; }))
		{
			continue;
		}
		const FBox Box = TerShanty::GetPieceWorldBox(*Mesh, WorldTransform);
		if (CutoutBounds.ContainsByPredicate([&Box](const FBox& Bounds) { return Bounds.Intersect(Box); }))
		{
			continue;
		}

		FString Key = Mesh->GetPathName();
		for (int32 Index = 0; Index < Component->GetNumMaterials(); ++Index)
		{
			const UMaterialInterface* Material = Component->GetMaterial(Index);
			Key += TEXT("|");
			Key += Material ? Material->GetPathName() : TEXT("-");
		}
		for (const FName Tag : Component->ComponentTags)
		{
			Key += TEXT("|#");
			Key += Tag.ToString();
		}
		const float PieceCullDistance = GetPieceCullDistance(*Component, *Mesh, WorldTransform);
		Key += FString::Printf(TEXT("|%d|%s|%d|%d|%d|%d|%d|%d|%d|%d|%.1f"), static_cast<int32>(Component->GetCollisionEnabled()),
			*Component->GetCollisionProfileName().ToString(), Component->CanEverAffectNavigation(), Component->CastShadow,
			Component->bRenderCustomDepth, Component->CustomDepthStencilValue, Component->bReceivesDecals,
			Component->bAffectDistanceFieldLighting, static_cast<int32>(Component->Mobility.GetValue()),
			IsSmallPiece(Mesh, Transform), PieceCullDistance);
		FGroup& Group = Groups.FindOrAdd(MoveTemp(Key));
		Group.CullDistance = PieceCullDistance;
		Group.Pieces.Add(Component);
		Group.Transforms.Add(Transform);
	}

#if WITH_EDITOR
	// Destroying components calls Modify() on the house. A build that is not a user edit (load, Blueprint recompile)
	// must leave a clean package clean, as RefreshHousePowerDrop does.
	UPackage* Package = GetPackage();
	const bool bRestoreClean = !World->IsGameWorld() && Package && !Package->IsDirty();
	ON_SCOPE_EXIT { if (bRestoreClean) { Package->SetDirtyFlag(false); } };
#endif

	for (TPair<FString, FGroup>& It : Groups)
	{
		FGroup& Group = It.Value;
		if (Group.Pieces.Num() < 2)
		{
			continue;
		}
		const UStaticMeshComponent* First = Group.Pieces[0];
		UStaticMesh* Mesh = First->GetStaticMesh();
		TArray<UMaterialInterface*> Materials;
		for (int32 Index = 0; Index < First->GetNumMaterials(); ++Index)
		{
			Materials.Add(First->GetMaterial(Index));
		}
		UInstancedStaticMeshComponent* Instanced = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transactional);
		TerShanty::SetupPiece(this, Instanced, Mesh, Materials, IsSmallPiece(Mesh, Group.Transforms[0]));
		Instanced->ComponentTags.Add(TerShanty::InstancedPieceTag);
		for (const FName Tag : First->ComponentTags)
		{
			if (Tag != TerShanty::PieceTag)
			{
				Instanced->ComponentTags.AddUnique(Tag);
			}
		}
		Instanced->SetMobility(First->Mobility);
		Instanced->SetCollisionProfileName(First->GetCollisionProfileName());
		Instanced->SetCollisionEnabled(First->GetCollisionEnabled());
		Instanced->SetCanEverAffectNavigation(First->CanEverAffectNavigation());
		Instanced->SetCastShadow(First->CastShadow);
		Instanced->SetRenderCustomDepth(First->bRenderCustomDepth);
		Instanced->SetCustomDepthStencilValue(First->CustomDepthStencilValue);
		Instanced->bReceivesDecals = First->bReceivesDecals;
		Instanced->bAffectDistanceFieldLighting = First->bAffectDistanceFieldLighting;
		Instanced->SetCullDistance(First->LDMaxDrawDistance);
		if (Group.CullDistance > 0.f)
		{
			const int32 End = static_cast<int32>(Group.CullDistance);
			Instanced->SetCullDistances(FMath::Max(0, End - 1000), End);
		}
		Instanced->RegisterComponent();
		Instanced->AddInstances(Group.Transforms, false, false);
		for (UStaticMeshComponent* Piece : Group.Pieces)
		{
			InstancedPieceNames.Add(Piece->GetFName());
			Piece->DestroyComponent();
		}
	}
}

bool ATerShantyHouse::IsInstancedPieceComponent(const UActorComponent* Component)
{
	return Component && Component->ComponentHasTag(TerShanty::InstancedPieceTag);
}

bool ATerShantyHouse::HasInstancedPieceIn(const FBox& WorldBounds) const
{
	TInlineComponentArray<UInstancedStaticMeshComponent*> Components(this);
	for (const UInstancedStaticMeshComponent* Instanced : Components)
	{
		const UStaticMesh* Mesh = Instanced->GetStaticMesh();
		if (!Mesh || !IsInstancedPieceComponent(Instanced) || !Instanced->Bounds.GetBox().Intersect(WorldBounds))
		{
			continue;
		}
		for (int32 Index = 0; Index < Instanced->GetInstanceCount(); ++Index)
		{
			FTransform WorldTransform;
			if (Instanced->GetInstanceTransform(Index, WorldTransform, true)
				&& TerShanty::GetPieceWorldBox(*Mesh, WorldTransform).Intersect(WorldBounds))
			{
				return true;
			}
		}
	}
	return false;
}

void ATerShantyHouse::BuildHouse_Implementation()
{
	AddHouseTypePieces();
	AddFoundation();
}

void ATerShantyHouse::ClearGeneratedPieces()
{
	TArray<UActorComponent*> Old;
	GetComponents(Old);
	for (UActorComponent* C : Old)
	{
		if (C && C->ComponentHasTag(TerShanty::GeneratedTag))
		{
			C->DestroyComponent();
		}
	}
}

bool ATerShantyHouse::IsSmallPiece(const UStaticMesh* Mesh, const FTransform& Transform) const
{
	if (!Mesh) return false;
	const FVector Size = Mesh->GetBoundingBox().GetSize() * Transform.GetScale3D().GetAbs();
	return Size.GetMax() < SmallPieceSize;
}

namespace TerShanty
{
	/** Shared component setup: tag (so Rebuild removes it), mobility, mesh, materials, shadow, cull distance, small-piece collision. */
	static void SetupPiece(ATerShantyHouse* House, UStaticMeshComponent* C, UStaticMesh* Mesh, TConstArrayView<UMaterialInterface*> Materials, bool bSmall)
	{
		// An instance component is saved with the house and kept when construction reruns (move, load, PIE streaming),
		// so only Rebuild replaces it.
		C->CreationMethod = EComponentCreationMethod::Instance;
		House->AddInstanceComponent(C);
		C->ComponentTags.Add(GeneratedTag);
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Mesh);
		C->SetupAttachment(House->Root);
		for (int32 m = 0; m < Materials.Num(); ++m)
		{
			if (Materials[m])
			{
				C->SetMaterial(m, Materials[m]);
			}
		}
		C->SetCastShadow(House->bCastShadow);
		const float Cull = bSmall ? (House->CullDistance > 0.f ? FMath::Min(House->CullDistance, House->SmallPieceCullDistance) : House->SmallPieceCullDistance) : House->CullDistance;
		C->SetCullDistance(Cull);
		if (bSmall && !House->bSmallPiecesCollide)
		{
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCanEverAffectNavigation(false);
		}
	}
}

UStaticMeshComponent* ATerShantyHouse::AddPiece(UStaticMesh* Mesh, const FTransform& Transform, const TArray<UMaterialInterface*>& Materials)
{
	if (!Mesh) return nullptr;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transactional);
	TerShanty::SetupPiece(this, C, Mesh, Materials, IsSmallPiece(Mesh, Transform));
	C->SetRelativeTransform(Transform);
	C->RegisterComponent();
	return C;
}

UInstancedStaticMeshComponent* ATerShantyHouse::AddInstancedPieces(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, const TArray<UMaterialInterface*>& Materials)
{
	if (!Mesh || Transforms.Num() == 0) return nullptr;
	const bool bSmall = IsSmallPiece(Mesh, Transforms[0]);
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transactional);
	TerShanty::SetupPiece(this, C, Mesh, Materials, bSmall);
	if (bSmall || CullDistance > 0.f)
	{
		const int32 End = static_cast<int32>(bSmall ? (CullDistance > 0.f ? FMath::Min(CullDistance, SmallPieceCullDistance) : SmallPieceCullDistance) : CullDistance);
		C->SetCullDistances(FMath::Max(0, End - 1000), End);
	}
	C->RegisterComponent();
	C->AddInstances(Transforms, false, false);
	return C;
}

void ATerShantyHouse::AddHouseTypePieces()
{
	if (!HouseType || UsesAuthoredPieces())
	{
		return;
	}
	// Group pieces that can share an instanced component: same mesh, same materials, same size class, no mirroring.
	struct FGroup
	{
		UStaticMesh* Mesh = nullptr;
		TArray<UMaterialInterface*> Materials;
		TArray<FTransform> Transforms;
	};
	TMap<FString, FGroup> Groups;
	for (const FTerShantyPiece& P : HouseType->Pieces)
	{
		if (!P.Mesh)
		{
			continue;
		}
		TArray<UMaterialInterface*> Mats;
		for (const TObjectPtr<UMaterialInterface>& M : P.Materials) Mats.Add(M.Get());
		const bool bMirrored = P.Transform.GetDeterminant() < 0.f;
		if (!bUseInstancing || bMirrored)
		{
			AddPiece(P.Mesh, P.Transform, Mats);
			continue;
		}
		FString Key = P.Mesh->GetPathName();
		for (UMaterialInterface* M : Mats)
		{
			Key += TEXT("|");
			Key += M ? M->GetPathName() : TEXT("-");
		}
		Key += IsSmallPiece(P.Mesh, P.Transform) ? TEXT("|s") : TEXT("|l");
		FGroup& G = Groups.FindOrAdd(Key);
		G.Mesh = P.Mesh;
		G.Materials = Mats;
		G.Transforms.Add(P.Transform);
	}
	for (TPair<FString, FGroup>& It : Groups)
	{
		FGroup& G = It.Value;
		if (G.Transforms.Num() == 1)
		{
			AddPiece(G.Mesh, G.Transforms[0], G.Materials);
		}
		else
		{
			AddInstancedPieces(G.Mesh, G.Transforms, G.Materials);
		}
	}
}

UStaticMeshComponent* ATerShantyHouse::AddFoundation()
{
	if (!(FoundationDepth > 0.f && FoundationMesh))
	{
		return nullptr;
	}
	FBox B = HouseType ? HouseType->LocalBounds : FBox(ForceInit);
	if (UsesAuthoredPieces())
	{
		TInlineComponentArray<UBoxComponent*> Components(this);
		for (const UBoxComponent* Component : Components)
		{
			if (Component->ComponentHasTag(TerShanty::BoundsTag))
			{
				B = TerShanty::GetLocalBounds(*Component);
				break;
			}
		}
	}
	if (!B.IsValid)
	{
		return nullptr;
	}
	const FVector MeshSize = FoundationMesh->GetBoundingBox().GetSize();
	const FVector MeshCenter = FoundationMesh->GetBoundingBox().GetCenter();
	if (MeshSize.X <= KINDA_SMALL_NUMBER || MeshSize.Y <= KINDA_SMALL_NUMBER || MeshSize.Z <= KINDA_SMALL_NUMBER)
	{
		return nullptr;
	}
	const FVector Scale(B.GetSize().X * FoundationInset / MeshSize.X, B.GetSize().Y * FoundationInset / MeshSize.Y, FoundationDepth / MeshSize.Z);
	const FVector Center(B.GetCenter().X, B.GetCenter().Y, B.Min.Z - FoundationDepth * 0.5f);
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transactional);
	TerShanty::SetupPiece(this, C, FoundationMesh, { FoundationMaterial.Get() }, false);
	C->SetCullDistance(CullDistance);
	C->SetRelativeTransform(FTransform(FQuat::Identity, Center - MeshCenter * Scale, Scale));
	C->RegisterComponent();
	return C;
}

// ---------------------------------------------------------------------------------------------------------------------
// House type anchors (entrance direction, door, drop wire attach point)
// ---------------------------------------------------------------------------------------------------------------------

void UTerShantyHouseType::ComputeAnchors(FVector2D& OutFront, FVector& OutDoor, FVector& OutDropWire) const
{
	const FBox B = LocalBounds.IsValid ? LocalBounds : FBox(FVector(-300, -300, 0), FVector(300, 300, 400));
	const FVector C = B.GetCenter();
	// The door piece closest to a wall of the bounds decides the front.
	double BestDist = TNumericLimits<double>::Max();
	FVector2D Front(1, 0);
	FVector Door(B.Max.X, C.Y, B.Min.Z);
	bool bFound = false;
	for (const FTerShantyPiece& P : Pieces)
	{
		if (!P.Mesh) continue;
		const FString Name = P.Mesh->GetName();
		if (!Name.Contains(TEXT("Door")) || Name.Contains(TEXT("Jamb"))) continue;
		const FVector L = P.Transform.GetLocation();
		const double D[4] = { B.Max.X - L.X, L.X - B.Min.X, B.Max.Y - L.Y, L.Y - B.Min.Y };
		const FVector2D N[4] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
		for (int32 k = 0; k < 4; ++k)
		{
			if (D[k] < BestDist)
			{
				BestDist = D[k];
				Front = N[k];
				Door = FVector(k == 0 ? B.Max.X : (k == 1 ? B.Min.X : L.X), k == 2 ? B.Max.Y : (k == 3 ? B.Min.Y : L.Y), B.Min.Z);
				bFound = true;
			}
		}
	}
	if (!bFound)
	{
		// No door piece: the long wall faces the alley.
		const FVector S = B.GetSize();
		Front = S.Y >= S.X ? FVector2D(1, 0) : FVector2D(0, 1);
		Door = Front.X > 0 ? FVector(B.Max.X, C.Y, B.Min.Z) : FVector(C.X, B.Max.Y, B.Min.Z);
	}
	// Drop wire: under the eave of the entrance wall, a third of the way along it, away from the door.
	const FVector2D Lat(-Front.Y, Front.X);
	const double HalfW = FMath::Abs(Lat.X) * B.GetExtent().X + FMath::Abs(Lat.Y) * B.GetExtent().Y;
	const double DoorLat = FVector2D::DotProduct(FVector2D(Door.X - C.X, Door.Y - C.Y), Lat);
	const double AnchorLat = (DoorLat >= 0 ? -0.35 : 0.35) * HalfW;
	const FVector2D Face2(Door.X, Door.Y);
	const FVector2D FaceCenter = Face2 - Lat * DoorLat;   // centre of the entrance wall
	const FVector2D A2 = FaceCenter + Lat * AnchorLat + Front * 5.0;
	OutFront = Front;
	OutDoor = Door;
	OutDropWire = FVector(A2.X, A2.Y, B.Min.Z + 0.8 * (B.Max.Z - B.Min.Z));
}

void UTerShantyHouseType::ComputeAutoAnchors()
{
	if (bManualAnchors) return;
	Modify();
	ComputeAnchors(FrontDirection, DoorLocation, DropWireAnchor);
}

void UTerShantyHouseType::ResolveAnchors(FVector2D& OutFront, FVector& OutDoor, FVector& OutDropWire) const
{
	const bool bStored = bManualAnchors || !DropWireAnchor.IsZero();
	if (bStored)
	{
		OutFront = FrontDirection.GetSafeNormal();
		if (OutFront.IsNearlyZero()) OutFront = FVector2D(1, 0);
		OutDoor = DoorLocation;
		OutDropWire = DropWireAnchor;
		return;
	}
	ComputeAnchors(OutFront, OutDoor, OutDropWire);
}

FString UTerShantyHouseType::ValidateAnchors() const
{
	FVector2D F; FVector D, W;
	ResolveAnchors(F, D, W);
	TArray<FString> Problems;
	if (!LocalBounds.IsValid) Problems.Add(TEXT("LocalBounds invalid"));
	if (!FMath::IsNearlyEqual(FrontDirection.Size(), 1.0, 0.01) && bManualAnchors) Problems.Add(TEXT("FrontDirection is not a unit vector"));
	const FBox Loose = LocalBounds.ExpandBy(FVector(30, 30, 30));
	if (LocalBounds.IsValid && !Loose.IsInside(D)) Problems.Add(TEXT("DoorLocation outside the house"));
	if (LocalBounds.IsValid && !Loose.IsInside(W)) Problems.Add(TEXT("DropWireAnchor outside the house"));
	if (LocalBounds.IsValid && W.Z < LocalBounds.Min.Z + 180.0) Problems.Add(TEXT("DropWireAnchor lower than 1.8 m"));
	return FString::Join(Problems, TEXT("; "));
}
