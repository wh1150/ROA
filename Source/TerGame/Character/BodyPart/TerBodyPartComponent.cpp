#include "Character/BodyPart/TerBodyPartComponent.h"

#include "Animation/AnimInstance.h"
#include "AnimationRuntime.h"
#include "Character/BodyPart/TerBodyPartDefinition.h"
#include "Character/BodyPart/TerTailAnimInstance.h"
#include "Character/BodyPart/TerWingActor.h"
#include "Character/TerPresentationMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerBodyPart, Log, All);

UTerBodyPartComponent::UTerBodyPartComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	// 외형 스태틱 포인트(사용자 2026-11-25 이미지). 좌우 포인트는 왼쪽 뼈(양쪽 아이템은 이후 확장).
	const auto AddPoint = [this](const TCHAR* Slot, const TCHAR* Bone) { Points.Add({FName(Slot), FName(Bone)}); };
	AddPoint(TEXT("HeadDeco"), TEXT("head"));
	AddPoint(TEXT("Shoulder"), TEXT("clavicle_l"));
	AddPoint(TEXT("Back"), TEXT("spine_03"));
	AddPoint(TEXT("Spine"), TEXT("spine_01"));
	AddPoint(TEXT("Tailbone"), TEXT("pelvis"));
	AddPoint(TEXT("Elbow"), TEXT("lowerarm_l"));
	AddPoint(TEXT("Hand"), TEXT("hand_l"));
	AddPoint(TEXT("Knee"), TEXT("calf_l"));
	AddPoint(TEXT("Foot"), TEXT("foot_l"));
}

void UTerBodyPartComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTerBodyPartComponent, Parts);
}

void UTerBodyPartComponent::BeginPlay()
{
	Super::BeginPlay();
	bStarted = true;
	if (GetOwner() && GetOwner()->HasAuthority() && Parts.IsEmpty())
	{
		Parts = DefaultParts;
	}
	ApplyParts();
}

void UTerBodyPartComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	TArray<FName> Slots;
	Spawned.GetKeys(Slots);
	TArray<FName> StaticSlots;
	SpawnedStatic.GetKeys(StaticSlots);
	Slots.Append(StaticSlots);
	for (const FName Slot : Slots)
	{
		Unequip(Slot);
	}
	for (TPair<FName, TSharedPtr<FStreamableHandle>>& It : Pending)
	{
		if (It.Value.IsValid())
		{
			It.Value->CancelHandle();
		}
	}
	Pending.Reset();
	PendingDefinitions.Reset();
	bStarted = false;
	Super::EndPlay(EndPlayReason);
}

void UTerBodyPartComponent::SetPart(const FName Slot, const TSoftObjectPtr<UTerBodyPartDefinition> Definition)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	FTerBodyPartSlot* Existing = Parts.FindByPredicate([Slot](const FTerBodyPartSlot& P) { return P.Slot == Slot; });
	if (Existing)
	{
		Existing->Definition = Definition;
	}
	else
	{
		Parts.Add({Slot, Definition});
	}
	ApplyParts();
}

void UTerBodyPartComponent::ClearPart(const FName Slot)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	Parts.RemoveAll([Slot](const FTerBodyPartSlot& P) { return P.Slot == Slot; });
	ApplyParts();
}

TSoftObjectPtr<UTerBodyPartDefinition> UTerBodyPartComponent::GetPartDefinition(const FName Slot) const
{
	const FTerBodyPartSlot* Found = Parts.FindByPredicate([Slot](const FTerBodyPartSlot& P) { return P.Slot == Slot; });
	return Found ? Found->Definition : TSoftObjectPtr<UTerBodyPartDefinition>();
}

TSoftObjectPtr<UTerBodyPartDefinition> UTerBodyPartComponent::GetSpawnedPartDefinition(const FName Slot) const
{
	const TSoftObjectPtr<UTerBodyPartDefinition>* Found = SpawnedDefinitions.Find(Slot);
	return Found ? *Found : TSoftObjectPtr<UTerBodyPartDefinition>();
}

USkeletalMeshComponent* UTerBodyPartComponent::GetPartComponent(const FName Slot) const
{
	const TObjectPtr<USkeletalMeshComponent>* Found = Spawned.Find(Slot);
	return Found ? Found->Get() : nullptr;
}

UStaticMeshComponent* UTerBodyPartComponent::GetStaticPartComponent(const FName Slot) const
{
	const TObjectPtr<UStaticMeshComponent>* Found = SpawnedStatic.Find(Slot);
	return Found ? Found->Get() : nullptr;
}

bool UTerBodyPartComponent::IsSpawned(const FName Slot) const
{
	return Spawned.Contains(Slot) || SpawnedStatic.Contains(Slot);
}

FName UTerBodyPartComponent::FindPointBone(const FName Slot) const
{
	const FTerBodyPartPoint* Point = Points.FindByPredicate([Slot](const FTerBodyPartPoint& P) { return P.Slot == Slot; });
	return Point ? Point->Bone : NAME_None;
}

void UTerBodyPartComponent::OnRep_Parts()
{
	ApplyParts();
}

bool UTerBodyPartComponent::IsDesired(const FTerBodyPartSlot& Part) const
{
	return Parts.Contains(Part);
}

void UTerBodyPartComponent::ApplyParts()
{
	if (!bStarted)
	{
		return;  // BeginPlay applies whatever replicated before it
	}
	// 1) slots that are gone or changed
	TArray<FName> Slots;
	Spawned.GetKeys(Slots);
	TArray<FName> StaticSlots;
	SpawnedStatic.GetKeys(StaticSlots);
	Slots.Append(StaticSlots);
	for (const FName Slot : Slots)
	{
		const TSoftObjectPtr<UTerBodyPartDefinition>* Def = SpawnedDefinitions.Find(Slot);
		if (!Def || !IsDesired({Slot, *Def}))
		{
			Unequip(Slot);
		}
	}
	TArray<FName> PendingSlots;
	Pending.GetKeys(PendingSlots);
	for (const FName Slot : PendingSlots)
	{
		if (!Parts.ContainsByPredicate([Slot](const FTerBodyPartSlot& P) { return P.Slot == Slot; }))
		{
			if (Pending[Slot].IsValid())
			{
				Pending[Slot]->CancelHandle();
			}
			Pending.Remove(Slot);
			PendingDefinitions.Remove(Slot);
		}
	}
	// 2) slots to equip; a dedicated server keeps the array only
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	for (const FTerBodyPartSlot& Part : Parts)
	{
		const TSoftObjectPtr<UTerBodyPartDefinition>* Loading = PendingDefinitions.Find(Part.Slot);
		const bool bAlreadyLoading = Loading && *Loading == Part.Definition && Pending.Contains(Part.Slot);
		if (!IsSpawned(Part.Slot) && !Part.Definition.IsNull() && !bAlreadyLoading)
		{
			RequestEquip(Part);
		}
	}
}

void UTerBodyPartComponent::RequestEquip(const FTerBodyPartSlot& Part)
{
	if (TSharedPtr<FStreamableHandle>* Existing = Pending.Find(Part.Slot))
	{
		if (Existing->IsValid())
		{
			(*Existing)->CancelHandle();
		}
	}
	PendingDefinitions.Add(Part.Slot, Part.Definition);
	FStreamableManager& Streamable = UAssetManager::GetStreamableManager();
	TWeakObjectPtr<UTerBodyPartComponent> WeakThis(this);
	// definition first, then its mesh and anim class; equip only if the slot still wants this definition
	Pending.Add(Part.Slot, Streamable.RequestAsyncLoad(Part.Definition.ToSoftObjectPath(),
		FStreamableDelegate::CreateLambda([WeakThis, Part]()
		{
			UTerBodyPartComponent* This = WeakThis.Get();
			const UTerBodyPartDefinition* Def = Part.Definition.Get();
			if (!This || !Def || !This->IsDesired(Part))
			{
				return;
			}
			TArray<FSoftObjectPath> Assets;
			// keep the definition in this handle too: the first handle is released below, and a GC before the
			// second stage completes would otherwise unload it (Equip would then see a null definition)
			Assets.Add(Part.Definition.ToSoftObjectPath());
			// a skeletal part has Mesh (+AnimClass), a static part has StaticMesh, a wing its actor class; leave empty paths out
			for (const FSoftObjectPath& Path : {Def->Mesh.ToSoftObjectPath(), Def->AnimClass.ToSoftObjectPath(),
				Def->StaticMesh.ToSoftObjectPath(), Def->WingActorClass.ToSoftObjectPath()})
			{
				if (!Path.IsNull())
				{
					Assets.Add(Path);
				}
			}
			This->Pending.Add(Part.Slot, UAssetManager::GetStreamableManager().RequestAsyncLoad(Assets,
				FStreamableDelegate::CreateLambda([WeakThis, Part]()
				{
					if (UTerBodyPartComponent* Inner = WeakThis.Get())
					{
						Inner->Pending.Remove(Part.Slot);
						if (Inner->IsDesired(Part) && !Inner->IsSpawned(Part.Slot))
						{
							Inner->Equip(Part);
						}
					}
				})));
		})));
}

USkeletalMeshComponent* UTerBodyPartComponent::FindBodyMesh(const UTerBodyPartDefinition* Definition) const
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return nullptr;
	}
	if (Definition && !Definition->AttachComponentName.IsNone())
	{
		TArray<USkeletalMeshComponent*> Meshes;
		Owner->GetComponents(Meshes);
		for (USkeletalMeshComponent* Mesh : Meshes)
		{
			if (Mesh->GetFName() == Definition->AttachComponentName)
			{
				return Mesh;
			}
		}
	}
	return TerPresentationMesh::Find(Owner);
}

void UTerBodyPartComponent::Equip(const FTerBodyPartSlot& Part)
{
	const UTerBodyPartDefinition* Def = Part.Definition.Get();
	AActor* Owner = GetOwner();
	USkeletalMeshComponent* Body = FindBodyMesh(Def);
	// a wing part spawns its actor BP, which carries its own mesh and ABP
	UClass* WingClass = Def ? Def->WingActorClass.Get() : nullptr;
	if (Def && !WingClass && Def->Mesh.IsNull() && !Def->StaticMesh.IsNull())
	{
		EquipStatic(Part, Def, Body);
		return;
	}
	USkeletalMesh* Mesh = Def ? Def->Mesh.Get() : nullptr;
	UClass* AnimClass = Def ? Def->AnimClass.Get() : nullptr;
	if (!Owner || !Body || (!Mesh && !WingClass))
	{
		UE_LOG(LogTerBodyPart, Warning, TEXT("BodyPart %s: cannot equip %s (body %s, mesh %s)"), *Part.Slot.ToString(),
			*Part.Definition.ToString(), Body ? *Body->GetName() : TEXT("none"), Mesh ? *Mesh->GetName() : TEXT("none"));
		return;
	}
	ATerWingActor* WingActor = nullptr;
	USkeletalMeshComponent* Comp = nullptr;
	if (WingClass)
	{
		FActorSpawnParameters Params;
		Params.Owner = Owner;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		WingActor = GetWorld()->SpawnActor<ATerWingActor>(WingClass, Params);
		if (!WingActor)
		{
			return;
		}
		Comp = WingActor->GetWingMesh();
		if (!Mesh && !Comp->GetSkeletalMeshAsset())
		{
			UE_LOG(LogTerBodyPart, Warning, TEXT("BodyPart %s: wing actor %s has no mesh"), *Part.Slot.ToString(), *WingClass->GetName());
			WingActor->Destroy();
			return;
		}
		WingActor->CustomTimeDilation = Owner->CustomTimeDilation;
		WingActor->SetActorHiddenInGame(Owner->IsHidden());
		WingActor->AddTickPrerequisiteComponent(Body);
	}
	else
	{
		const FName Name = MakeUniqueObjectName(Owner, USkeletalMeshComponent::StaticClass(),
			*FString::Printf(TEXT("BodyPart_%s"), *Part.Slot.ToString()));
		Comp = NewObject<USkeletalMeshComponent>(Owner, Name, RF_Transient);
	}
	FName AttachBone = NAME_None;
	FTransform Relative = FTransform::Identity;
	if (!Def->AttachBoneName.IsNone())
	{
		const USkinnedAsset* BodyAsset = Body->GetSkinnedAsset();
		const int32 BoneIndex = BodyAsset ? BodyAsset->GetRefSkeleton().FindBoneIndex(Def->AttachBoneName) : INDEX_NONE;
		if (BoneIndex != INDEX_NONE)
		{
			AttachBone = Def->AttachBoneName;
			Relative = FAnimationRuntime::GetComponentSpaceTransformRefPose(BodyAsset->GetRefSkeleton(), BoneIndex).Inverse();
		}
		else
		{
			UE_LOG(LogTerBodyPart, Warning, TEXT("BodyPart %s: attach bone %s not on %s, attached at the mesh origin"),
				*Part.Slot.ToString(), *Def->AttachBoneName.ToString(), *Body->GetName());
		}
	}
	if (WingActor)
	{
		Comp->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, AttachBone);
	}
	else
	{
		Comp->SetupAttachment(Body, AttachBone);
	}
	Comp->SetRelativeTransform(Relative);
	if (Mesh)  // a wing actor BP keeps its own mesh and ABP unless the definition overrides them
	{
		Comp->SetSkeletalMeshAsset(Mesh);
	}
	if (AnimClass)
	{
		Comp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		Comp->SetAnimInstanceClass(AnimClass);
	}
	Comp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetSimulatePhysics(false);
	Comp->SetCanEverAffectNavigation(false);
	if (Def->bCopyBodyLightingChannels)
	{
		Comp->LightingChannels = Body->LightingChannels;
	}
	Comp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;
	Comp->bSyncAttachParentLOD = true;
	Comp->AddTickPrerequisiteComponent(Body);  // same-frame body pose: no one-frame lag
	if (WingActor)
	{
		SpawnedWings.Add(Part.Slot, WingActor);
	}
	else
	{
		Comp->RegisterComponent();
		Owner->AddInstanceComponent(Comp);
	}
	if (UTerTailAnimInstance* Tail = Cast<UTerTailAnimInstance>(Comp->GetAnimInstance()))
	{
		Tail->InitFromDefinition(Def, Body);
	}
	Spawned.Add(Part.Slot, Comp);
	SpawnedDefinitions.Add(Part.Slot, Part.Definition);
	Pending.Remove(Part.Slot);
	PendingDefinitions.Remove(Part.Slot);
	UE_LOG(LogTerBodyPart, Log, TEXT("BodyPart %s: equipped %s on %s"), *Part.Slot.ToString(),
		*GetNameSafe(Comp->GetSkeletalMeshAsset()), *Body->GetName());
}

void UTerBodyPartComponent::EquipStatic(const FTerBodyPartSlot& Part, const UTerBodyPartDefinition* Def, USkeletalMeshComponent* Body)
{
	AActor* Owner = GetOwner();
	UStaticMesh* Mesh = Def->StaticMesh.Get();
	if (!Owner || !Body || !Mesh)
	{
		UE_LOG(LogTerBodyPart, Warning, TEXT("BodyPart %s: cannot equip static %s (body %s, mesh %s)"), *Part.Slot.ToString(),
			*Part.Definition.ToString(), Body ? *Body->GetName() : TEXT("none"), Mesh ? *Mesh->GetName() : TEXT("none"));
		return;
	}
	// 포인트 뼈 -> 정의의 뼈 -> 몸 메시 원점
	FName AttachBone = FindPointBone(Part.Slot);
	if (AttachBone.IsNone())
	{
		AttachBone = Def->AttachBoneName;
	}
	const USkinnedAsset* BodyAsset = Body->GetSkinnedAsset();
	if (!AttachBone.IsNone() && (!BodyAsset || BodyAsset->GetRefSkeleton().FindBoneIndex(AttachBone) == INDEX_NONE))
	{
		UE_LOG(LogTerBodyPart, Warning, TEXT("BodyPart %s: attach bone %s not on %s, attached at the mesh origin"),
			*Part.Slot.ToString(), *AttachBone.ToString(), *Body->GetName());
		AttachBone = NAME_None;
	}
	const FName Name = MakeUniqueObjectName(Owner, UStaticMeshComponent::StaticClass(),
		*FString::Printf(TEXT("BodyPart_%s"), *Part.Slot.ToString()));
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(Owner, Name, RF_Transient);
	Comp->SetupAttachment(Body, AttachBone);
	Comp->SetRelativeTransform(Def->AttachTransform);
	Comp->SetStaticMesh(Mesh);
	Comp->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetSimulatePhysics(false);
	Comp->SetCanEverAffectNavigation(false);
	if (Def->bCopyBodyLightingChannels)
	{
		Comp->LightingChannels = Body->LightingChannels;
	}
	Comp->RegisterComponent();
	Owner->AddInstanceComponent(Comp);
	SpawnedStatic.Add(Part.Slot, Comp);
	SpawnedDefinitions.Add(Part.Slot, Part.Definition);
	Pending.Remove(Part.Slot);
	PendingDefinitions.Remove(Part.Slot);
	UE_LOG(LogTerBodyPart, Log, TEXT("BodyPart %s: equipped static %s on %s (%s)"), *Part.Slot.ToString(), *Mesh->GetName(),
		*Body->GetName(), *AttachBone.ToString());
}

void UTerBodyPartComponent::Unequip(const FName Slot)
{
	AActor* Owner = GetOwner();
	TObjectPtr<ATerWingActor> WingActor;
	SpawnedWings.RemoveAndCopyValue(Slot, WingActor);
	TObjectPtr<USkeletalMeshComponent> Comp;
	if (Spawned.RemoveAndCopyValue(Slot, Comp) && Comp)
	{
		if (Owner && !WingActor)
		{
			Owner->RemoveInstanceComponent(Comp);
		}
		if (!WingActor)
		{
			Comp->DestroyComponent();
		}
		UE_LOG(LogTerBodyPart, Log, TEXT("BodyPart %s: unequipped"), *Slot.ToString());
	}
	if (WingActor)
	{
		WingActor->Destroy();
	}
	TObjectPtr<UStaticMeshComponent> StaticComp;
	if (SpawnedStatic.RemoveAndCopyValue(Slot, StaticComp) && StaticComp)
	{
		if (Owner)
		{
			Owner->RemoveInstanceComponent(StaticComp);
		}
		StaticComp->DestroyComponent();
		UE_LOG(LogTerBodyPart, Log, TEXT("BodyPart %s: unequipped static"), *Slot.ToString());
	}
	SpawnedDefinitions.Remove(Slot);
}
