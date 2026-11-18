#include "TerArmorWalkerValidator.h"

#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Boss/TerBossArmorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/InheritableComponentHandler.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstance.h"
#include "VFX/TerArmorVFXComponent.h"
#include "VFX/TerArmorVFXProfile.h"

#define LOCTEXT_NAMESPACE "TerArmorWalkerValidator"

namespace
{
struct FComponentTemplate
{
	FName Name;
	UActorComponent* Component = nullptr;
};

/** Native CDO components plus SCS templates of the whole Blueprint chain, with child overrides applied. */
TArray<FComponentTemplate> CollectTemplates(UBlueprintGeneratedClass* Leaf)
{
	TArray<FComponentTemplate> Result;
	if (const AActor* CDO = Cast<AActor>(Leaf->GetDefaultObject()))
	{
		for (UActorComponent* Component : TInlineComponentArray<UActorComponent*>(CDO))
		{
			Result.Add({ Component->GetFName(), Component });
		}
	}
	for (UClass* Class = Leaf; Class; Class = Class->GetSuperClass())
	{
		const UBlueprintGeneratedClass* Owner = Cast<UBlueprintGeneratedClass>(Class);
		if (!Owner || !Owner->SimpleConstructionScript)
		{
			continue;
		}
		for (USCS_Node* Node : Owner->SimpleConstructionScript->GetAllNodes())
		{
			if (!Node)
			{
				continue;
			}
			UActorComponent* Template = Node->ComponentTemplate;
			const FComponentKey Key(Node);
			for (UClass* Child = Leaf; Child != Class; Child = Child->GetSuperClass())
			{
				UBlueprintGeneratedClass* ChildClass = Cast<UBlueprintGeneratedClass>(Child);
				UInheritableComponentHandler* Handler = ChildClass ? ChildClass->GetInheritableComponentHandler() : nullptr;
				if (UActorComponent* Override = Handler ? Handler->GetOverridenComponentTemplate(Key) : nullptr)
				{
					Template = Override;
					break;
				}
			}
			if (Template)
			{
				Result.Add({ Node->GetVariableName(), Template });
			}
		}
	}
	return Result;
}

template <typename T>
T* FindTemplate(const TArray<FComponentTemplate>& Templates)
{
	for (const FComponentTemplate& Template : Templates)
	{
		if (T* Component = Cast<T>(Template.Component))
		{
			return Component;
		}
	}
	return nullptr;
}

bool DerivesFrom(const UMaterialInterface* Material, const UMaterialInterface* Base)
{
	while (Material && Material != Base)
	{
		const UMaterialInstance* Instance = Cast<UMaterialInstance>(Material);
		Material = Instance ? Instance->Parent.Get() : nullptr;
	}
	return Material != nullptr;
}

UBlueprintGeneratedClass* GetActorClass(UObject* Asset)
{
	const UBlueprint* Blueprint = Cast<UBlueprint>(Asset);
	UBlueprintGeneratedClass* Class = Blueprint ? Cast<UBlueprintGeneratedClass>(Blueprint->GeneratedClass) : nullptr;
	return Class && Class->IsChildOf(AActor::StaticClass()) ? Class : nullptr;
}
}

bool UTerArmorWalkerValidator::CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject,
	FDataValidationContext& InContext) const
{
	UBlueprintGeneratedClass* Class = GetActorClass(InObject);
	if (!Class)
	{
		return false;
	}
	const UTerArmorVFXComponent* VFX = FindTemplate<UTerArmorVFXComponent>(CollectTemplates(Class));
	return VFX && VFX->Profile;
}

EDataValidationResult UTerArmorWalkerValidator::ValidateLoadedAsset_Implementation(const FAssetData& InAssetData,
	UObject* InAsset, FDataValidationContext& Context)
{
	const TArray<FComponentTemplate> Templates = CollectTemplates(GetActorClass(InAsset));
	const UTerArmorVFXProfile* Profile = FindTemplate<UTerArmorVFXComponent>(Templates)->Profile;
	const UBossArmorComponent* Armor = FindTemplate<UBossArmorComponent>(Templates);
	bool bValid = true;
	const auto Fail = [&](const FText& Message)
	{
		AssetFails(InAsset, Message);
		bValid = false;
	};

	if (Profile->bHealthDriven)
	{
		// Health-driven parts have no armor entries, visuals or debris; their sockets and death needs are checked here.
		const FComponentTemplate* Body = Templates.FindByPredicate([](const FComponentTemplate& Template)
		{
			return Template.Name == ACharacter::MeshComponentName && Template.Component->IsA<USkeletalMeshComponent>();
		});
		const USkeletalMesh* BodyMesh = Body ? CastChecked<USkeletalMeshComponent>(Body->Component)->GetSkeletalMeshAsset() : nullptr;
		if (!BodyMesh)
		{
			Fail(LOCTEXT("MissingBodyMesh", "Health-driven armor VFX requires a character mesh."));
			return EDataValidationResult::Invalid;
		}
		for (const FTerArmorVFXPart& Part : Profile->Parts)
		{
			for (const FName Socket : { Part.Smoke.SocketName, Part.Sparks.SocketName })
			{
				if (!BodyMesh->FindSocket(Socket) && BodyMesh->GetRefSkeleton().FindBoneIndex(Socket) == INDEX_NONE)
				{
					Fail(FText::Format(LOCTEXT("MissingHealthSocket", "Part '{0}' uses '{1}', which '{2}' does not have."),
						FText::FromName(Part.EntryId), FText::FromName(Socket), FText::FromString(BodyMesh->GetName())));
				}
			}
			if (Part.TwitchAngle > 0.0f && BodyMesh->GetRefSkeleton().FindBoneIndex(Part.TwitchBone) == INDEX_NONE)
			{
				Fail(FText::Format(LOCTEXT("MissingTwitchBone", "Part '{0}' twitches bone '{1}', which '{2}' does not have."),
					FText::FromName(Part.EntryId), FText::FromName(Part.TwitchBone), FText::FromString(BodyMesh->GetName())));
			}
		}
		if (Profile->Death.Montage)
		{
			if (!BodyMesh->GetPhysicsAsset())
			{
				Fail(LOCTEXT("MissingRigorPhysics", "A health-driven death ragdolls the character mesh, which has no physics asset."));
			}
			const bool bHasDissolveMesh = Templates.ContainsByPredicate([](const FComponentTemplate& Template)
			{
				return Template.Component->IsA<USkeletalMeshComponent>() && Template.Component->ComponentHasTag(TEXT("CorpseDissolve"));
			});
			if (!Profile->bKeepRemainsUntilLevelUnload && !bHasDissolveMesh)
			{
				Fail(LOCTEXT("NoHealthDissolveMesh", "No skeletal mesh is tagged 'CorpseDissolve'; the corpse cannot dissolve."));
			}
		}
		if (bValid)
		{
			AssetPasses(InAsset);
		}
		return bValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
	}

	if (!Armor)
	{
		Fail(LOCTEXT("MissingArmor", "Armor VFX requires a UBossArmorComponent on the same actor."));
		return EDataValidationResult::Invalid;
	}

	TSet<FName> HurtBoxNames;
	TArray<const USkeletalMeshComponent*> SkeletalMeshes;
	for (const FComponentTemplate& Template : Templates)
	{
		if (Template.Component->IsA<UAIHurtboxComponent>())
		{
			HurtBoxNames.Add(Template.Name);
		}
		if (const USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(Template.Component))
		{
			SkeletalMeshes.Add(Skeletal);
		}
	}

	TSet<FName> ArmorEntryIds;
	for (const FBossArmorEntryDefinition& Entry : Armor->ArmorEntries)
	{
		ArmorEntryIds.Add(Entry.EntryId);
		for (const FName HurtBox : Entry.HurtBoxes)
		{
			if (!HurtBoxNames.Contains(HurtBox))
			{
				Fail(FText::Format(LOCTEXT("MissingHurtBox", "Armor entry '{0}' references missing HurtBox '{1}'."),
					FText::FromName(Entry.EntryId), FText::FromName(HurtBox)));
			}
		}
		const bool bHasPart = Profile->Parts.ContainsByPredicate([&Entry](const FTerArmorVFXPart& Part)
		{
			return Part.EntryId == Entry.EntryId;
		});
		if (!Entry.HurtBoxes.IsEmpty() && !bHasPart)
		{
			AssetWarning(InAsset, FText::Format(LOCTEXT("EntryWithoutPart",
				"Part armor entry '{0}' has no part in profile '{1}'; it breaks without presentation."),
				FText::FromName(Entry.EntryId), FText::FromString(Profile->GetName())));
		}
	}

	for (const FTerArmorVFXPart& Part : Profile->Parts)
	{
		if (!ArmorEntryIds.Contains(Part.EntryId))
		{
			Fail(FText::Format(LOCTEXT("PartWithoutEntry", "Profile part '{0}' has no armor entry with the same EntryId."),
				FText::FromName(Part.EntryId)));
		}
		const bool bHasVisual = SkeletalMeshes.ContainsByPredicate([&Part](const USkeletalMeshComponent* Skeletal)
		{
			return Skeletal->ComponentHasTag(TEXT("ArmorVisual")) && Skeletal->ComponentHasTag(Part.EntryId);
		});
		if (!bHasVisual)
		{
			Fail(FText::Format(LOCTEXT("MissingVisual",
				"Profile part '{0}' needs a skeletal mesh tagged 'ArmorVisual' and '{0}'."), FText::FromName(Part.EntryId)));
		}
	}

	int32 DissolveMeshCount = 0;
	for (const USkeletalMeshComponent* Skeletal : SkeletalMeshes)
	{
		if (!Skeletal->ComponentHasTag(TEXT("CorpseDissolve")))
		{
			continue;
		}
		++DissolveMeshCount;
		for (int32 Slot = 0; Slot < Skeletal->GetNumMaterials(); ++Slot)
		{
			const UMaterialInterface* Material = Skeletal->GetMaterial(Slot);
			const bool bSwappable = Profile->Death.Materials.ContainsByPredicate([Material](const FTerArmorDissolveMaterial& Pair)
			{
				return DerivesFrom(Material, Pair.Intact);
			});
			if (!bSwappable)
			{
				Fail(FText::Format(LOCTEXT("UndissolvableMaterial",
					"'{0}' slot {1} uses '{2}', which derives from no profile intact material, so it will not dissolve."),
					FText::FromString(Skeletal->GetName()), Slot, FText::FromString(GetNameSafe(Material))));
			}
		}
	}
	if (DissolveMeshCount == 0)
	{
		Fail(LOCTEXT("NoDissolveMesh", "No skeletal mesh is tagged 'CorpseDissolve'; the corpse cannot dissolve."));
	}

	if (Profile->RetainedMesh)
	{
		const FComponentTemplate* Remnant = Templates.FindByPredicate([](const FComponentTemplate& Template)
		{
			return Template.Name == TEXT("ArmorRemnant_Body") && Template.Component->IsA<USkeletalMeshComponent>();
		});
		if (!Remnant)
		{
			Fail(LOCTEXT("MissingRemnant", "Profile has a retained mesh but the Blueprint has no 'ArmorRemnant_Body' skeletal mesh."));
		}
		else if (CastChecked<USkeletalMeshComponent>(Remnant->Component)->GetSkeletalMeshAsset() != Profile->RetainedMesh)
		{
			AssetWarning(InAsset, LOCTEXT("StaleRemnant",
				"'ArmorRemnant_Body' does not use the profile's retained mesh; it is swapped at BeginPlay. Rerun the bake."));
		}
	}

	if (bValid)
	{
		AssetPasses(InAsset);
	}
	return bValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}

#undef LOCTEXT_NAMESPACE
