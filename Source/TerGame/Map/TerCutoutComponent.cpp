// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerCutoutComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Map/TerCutoutShapes.h"
#include "Map/TerDecalSettings.h"
#include "Materials/MaterialInstanceConstant.h"
#include "SceneTypes.h"
#include "TerLogChannels.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

namespace TerCutout
{
	static const FName CapTag(TEXT("TerCutoutCap"));
	/** House service drops (TerSlumUtilities::RefreshHousePowerDrop): never cut, see UpdateTargets. */
	static const FName PowerDropTag(TEXT("ShantyPowerDrop"));
	/** Put on a cut mesh whose Affect Distance Field Lighting the cutout turned off, so the release turns it back on. */
	static const FName DistanceFieldOffTag(TEXT("TerCutoutDistanceFieldOff"));

	static int32 SlotBase(int32 Slot) { return Slot * UTerCutoutComponent::FloatsPerCutout; }

	static float ReadFloat(const UPrimitiveComponent* Target, int32 Index)
	{
		const TArray<float>& Data = Target->GetDefaultCustomPrimitiveData().Data;
		return Data.IsValidIndex(Index) ? Data[Index] : 0.0f;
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
#endif
}

UTerCutoutComponent::UTerCutoutComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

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
#if WITH_EDITOR
	// A cutout added in a Blueprint has no Apply button (the editor hides CallInEditor on component templates), and the
	// construction script recreates it and the meshes it cut on every rebuild. So it applies itself in editor worlds,
	// with an id taken from its path that stays the same across rebuilds and does not claim a second slot.
	const UWorld* World = GetWorld();
	if (World && World->IsEditorWorld() && !World->IsGameWorld() && !HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
		&& (CreationMethod == EComponentCreationMethod::SimpleConstructionScript || CreationMethod == EComponentCreationMethod::UserConstructionScript))
	{
		CutoutId = static_cast<int32>(FCrc::StrCrc32(*GetPathName()) & ((1u << 23) - 1));
		CutoutId = FMath::Max(CutoutId, 1);
		bPendingApply = true;
	}
#endif
	// Other actors may still be loading; apply or build the fill on the next frame.
	ScheduleCapRebuild();
}

void UTerCutoutComponent::OnUnregister()
{
	if (PendingCapRebuild.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PendingCapRebuild);
		PendingCapRebuild.Reset();
	}
	DestroyCaps();
	Super::OnUnregister();
}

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
			if (!Target || !Target->GetStaticMesh() || Target->IsA<UInstancedStaticMeshComponent>() || Target->ComponentHasTag(TerCutout::CapTag) || IsExcluded(Target))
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
			Cap->SetupAttachment(this);
			Cap->RegisterComponent();
			Cap->SetWorldTransform(CapTransform);
			for (int32 Index = 0; Index < Cap->GetNumMaterials(); ++Index)
			{
				Cap->SetMaterial(Index, CapMaterial);
			}
			// The box of the mesh being cut: MM_TerCutoutCap keeps only the part of the shape inside it.
			const FTransform& TargetTransform = Target->GetComponentTransform();
			const FVector Center = TargetTransform.TransformPosition(LocalBox.GetCenter());
			const FQuat Rotation = TargetTransform.GetRotation();
			const FVector TargetExtent = (LocalBox.GetExtent() * TargetTransform.GetScale3D()).GetAbs();
			Cap->SetCustomPrimitiveDataVector4(0, FVector4(Center.X, Center.Y, Center.Z, 0.0));
			Cap->SetCustomPrimitiveDataVector4(4, FVector4(Rotation.X, Rotation.Y, Rotation.Z, Rotation.W));
			Cap->SetCustomPrimitiveDataVector4(8, FVector4(TargetExtent.X, TargetExtent.Y, TargetExtent.Z, 0.0));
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
}

int32 UTerCutoutComponent::FindOwnSlot(const UPrimitiveComponent* Target) const
{
	for (int32 Slot = 0; Slot < SlotsPerMesh; ++Slot)
	{
		const int32 Base = TerCutout::SlotBase(Slot);
		if (TerCutout::ReadFloat(Target, Base + 3) > 0.5f
			&& FMath::RoundToInt(TerCutout::ReadFloat(Target, Base + 11)) == CutoutId)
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
	if (!World || CutoutId == 0)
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
		return FMath::IsNearlyEqual(TerCutout::ReadFloat(Target, InsetDataIndex + Slot), HoleInset, 1.e-4f);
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

	int32 Applied = 0, Released = 0, Full = 0, Unchanged = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || (bOnlyOwnerComponents && Actor != GetOwner()))
		{
			continue;
		}
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Actor);
		for (UStaticMeshComponent* Target : Meshes)
		{
			// Fill meshes of any cutout are never cut themselves (their custom data holds the fill box). House power drops
			// are skipped too: the house construction script rebuilds them on every load without cut data, so cutting them
			// rewrote (and dirtied) every house whose drop wire passed through one of its cutouts each time a map opened.
			if (!Target || !Target->GetStaticMesh() || Target->ComponentHasTag(TerCutout::CapTag) || Target->ComponentHasTag(TerCutout::PowerDropTag)
				|| !Target->Bounds.GetBox().Intersect(SearchBounds))
			{
				continue;
			}
			// An excluded mesh is treated as not overlapping, so a slot it already holds is released.
			const bool bOverlaps = !bClearOnly && !IsExcluded(Target) && Target->Bounds.GetBox().Intersect(NewBounds);
			int32 Slot = FindOwnSlot(Target);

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
				if (SlotMatches(Target, Slot) && !NeedsMaterialSwap(Target) && !Target->bAffectDistanceFieldLighting)
				{
					++Unchanged;
					continue;
				}
				Target->Modify();
				WriteSlot(Target, Slot);
				SwapToCutoutMaterials(Target);
				DisableDistanceField(Target);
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
				++Released;
			}
		}
	}

	LastAppliedBounds = bClearOnly ? FBox(ForceInit) : NewBounds;
	RebuildCaps();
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
	if (PropertyChangedEvent.ChangeType != EPropertyChangeType::Interactive)
	{
		ApplyCutout();
	}
}
#endif
