#include "Common/TerGameFeatureAction_PreloadDroneAssets.h"

#include "Character/TerStrafeDrone.h"
#include "Common/TerDroneCarrierDeathComponent.h"
#include "Common/TerRandomMuzzleFlashComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstance.h"
#include "NiagaraComponent.h"
#include "TerLogChannels.h"
#include "VFX/TerArmorVFXProfile.h"

namespace TerDronePreloadPrivate
{
	UMaterialInterface* ResolveCorpseMaterial(UMaterialInterface* Material, const FTerDroneCorpseDissolve* Dissolve)
	{
		if (Dissolve)
		{
			for (UMaterialInterface* Source = Material; Source;)
			{
				if (const TObjectPtr<UMaterialInterface>* Variant = Dissolve->Replacements.Find(Source)) return *Variant;
				const UMaterialInstance* Instance = Cast<UMaterialInstance>(Source);
				Source = Instance ? Instance->Parent.Get() : nullptr;
			}
		}
		return Material;
	}

	template <typename T>
	T* CreateWarmupMesh(AActor* Owner)
	{
		T* Mesh = NewObject<T>(Owner);
		// SetStaticMesh can update the navigation octree before the component is registered.
		Mesh->SetCanEverAffectNavigation(false);
		return Mesh;
	}

	void RegisterMesh(UMeshComponent* Mesh, const TArray<UMaterialInterface*>& Materials,
		const FTerDroneCorpseDissolve* Dissolve, TArray<TObjectPtr<UPrimitiveComponent>>& OutComponents,
		TArray<TObjectPtr<UMaterialInterface>>& OutMaterials)
	{
		for (int32 Index = 0; Index < Materials.Num(); ++Index)
		{
			UMaterialInterface* Material = ResolveCorpseMaterial(Materials[Index], Dissolve);
			Mesh->SetMaterial(Index, Material);
			if (Material) OutMaterials.AddUnique(Material);
		}
		Mesh->SetVisibility(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetComponentTickEnabled(false);
		Mesh->RegisterComponent();
		OutComponents.Add(Mesh);
	}

	void AddComponent(AActor* Owner, const UMeshComponent* Source, const FTerDroneCorpseDissolve* Dissolve,
		TArray<TObjectPtr<UPrimitiveComponent>>& OutComponents, TArray<TObjectPtr<UMaterialInterface>>& OutMaterials)
	{
		if (const USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(Source))
		{
			if (!Skeletal->GetSkeletalMeshAsset()) return;
			USkeletalMeshComponent* Mesh = CreateWarmupMesh<USkeletalMeshComponent>(Owner);
			Mesh->SetSkeletalMeshAsset(Skeletal->GetSkeletalMeshAsset());
			RegisterMesh(Mesh, Source->GetMaterials(), Dissolve, OutComponents, OutMaterials);
		}
		else if (const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Source))
		{
			if (!Static->GetStaticMesh()) return;
			UStaticMeshComponent* Mesh;
			if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Source))
			{
				UInstancedStaticMeshComponent* Instances = CreateWarmupMesh<UInstancedStaticMeshComponent>(Owner);
				Instances->SetNumCustomDataFloats(FMath::Max(1, Instanced->NumCustomDataFloats));
				Instances->AddInstance(FTransform::Identity);
				Mesh = Instances;
			}
			else if (Source->IsA<USplineMeshComponent>())
			{
				Mesh = CreateWarmupMesh<USplineMeshComponent>(Owner);
			}
			else
			{
				Mesh = CreateWarmupMesh<UStaticMeshComponent>(Owner);
			}
			Mesh->SetStaticMesh(Static->GetStaticMesh());
			RegisterMesh(Mesh, Source->GetMaterials(), Dissolve, OutComponents, OutMaterials);
		}
	}

	/** 디졸브 변형과 디졸브 부모(디졸브 시작 때 MID로 패턴 텍스처를 복사)가 쓰는 텍스처 중 원본 머티리얼에는 없는 것만 고른다. */
	void GatherDissolveOnlyTextures(const FTerDroneCorpseDissolve& Dissolve, UMaterialInterface* Parent, TArray<TObjectPtr<UTexture2D>>& OutTextures)
	{
		if (!Parent || Dissolve.Replacements.IsEmpty()) return;
		TArray<UTexture*> Dissolving, Original, Used;
		Parent->GetUsedTextures(Dissolving);
		for (const auto& Pair : Dissolve.Replacements)
		{
			if (Pair.Value) { Pair.Value->GetUsedTextures(Used); for (UTexture* Texture : Used) Dissolving.AddUnique(Texture); }
			if (Pair.Key) { Pair.Key->GetUsedTextures(Used); for (UTexture* Texture : Used) Original.AddUnique(Texture); }
		}
		for (UTexture* Texture : Dissolving)
		{
			if (UTexture2D* Texture2D = Cast<UTexture2D>(Texture); Texture2D && !Original.Contains(Texture)) OutTextures.AddUnique(Texture2D);
		}
	}

	/** 적 클래스와, 그 클래스가 자식 액터로 붙이는 클래스들(모체의 로터·해치·유체 등). 자식 클래스는 적 클래스의 하드 참조라 이미 로드돼 있다. */
	void GatherClasses(UClass* Class, TArray<UClass*>& OutClasses)
	{
		if (!Class || OutClasses.Contains(Class)) return;
		OutClasses.Add(Class);
		TArray<const UChildActorComponent*> Children;
		AActor::GetActorClassDefaultComponents<UChildActorComponent>(Class, Children);
		for (const UChildActorComponent* Child : Children) GatherClasses(Child->GetChildActorClass(), OutClasses);
	}
}

void UTerGameFeatureAction_PreloadDroneAssets::OnGameFeatureActivatingAsync(
	FGameFeatureActivatingContext& Context, FSimpleDelegate OnComplete)
{
	Super::OnGameFeatureActivatingAsync(Context, FSimpleDelegate::CreateWeakLambda(this, [this, OnComplete]()
	{
		UE_LOG(LogTerExperience, Log, TEXT("DRONE PRELOAD: %d BP classes and their hard references ready."), GetEnemyClasses().Num());
		OnComplete.ExecuteIfBound();
	}));
}

void UTerGameFeatureAction_PreloadDroneAssets::CollectNiagaraWarmupSystems(TArray<UNiagaraSystem*>& OutSystems) const
{
	const int32 Before = OutSystems.Num();
	auto Add = [&OutSystems](UNiagaraSystem* System) { if (System) OutSystems.AddUnique(System); };
	for (const TSoftClassPtr<APawn>& Reference : GetEnemyClasses())
	{
		UClass* Class = Reference.Get();
		if (!Class) continue; // The inherited async activation fails before warmup if a class cannot load.
		if (const ATerStrafeDrone* Drone = Cast<ATerStrafeDrone>(Class->GetDefaultObject()))
		{
			for (UNiagaraSystem* System : { Drone->StrafeWarningFX.Get(), Drone->BulletImpactFX.Get(), Drone->BulletTrailFX.Get(),
				Drone->ShellEjectionFX.Get(), Drone->RideHitImpactFX.Get(), Drone->RideHitSparkFX.Get(), Drone->ThrowExplosionFX.Get(),
				Drone->CrashExplosionFX.Get(), Drone->SwordPlantFX.Get(), Drone->SwordSparkFX.Get() }) Add(System);
		}
		TArray<UClass*> Classes;
		TerDronePreloadPrivate::GatherClasses(Class, Classes);
		for (UClass* Part : Classes)
		{
			TArray<const UNiagaraComponent*> Niagara;
			AActor::GetActorClassDefaultComponents<UNiagaraComponent>(Part, Niagara);
			for (const UNiagaraComponent* Component : Niagara) Add(Component->GetAsset());
			TArray<const UTerRandomMuzzleFlashComponent*> Muzzles;
			AActor::GetActorClassDefaultComponents<UTerRandomMuzzleFlashComponent>(Part, Muzzles);
			for (const UTerRandomMuzzleFlashComponent* Muzzle : Muzzles)
				for (UNiagaraSystem* System : Muzzle->FlashSystems) Add(System);
		}
		if (const UTerDroneCarrierDeathComponent* Death = AActor::GetActorClassDefaultComponent<UTerDroneCarrierDeathComponent>(Class))
		{
			Add(Death->PanelPopFX);
			Add(Death->DebrisImpactDustFX);
			for (const auto* Group : { &Death->HoleSparkFX, &Death->HoleElectricFX, &Death->FinalExplosionFX, &Death->DebrisSparkFX })
				for (UNiagaraSystem* System : *Group) Add(System);
			if (Death->DebrisSmokeEffects) Add(Death->DebrisSmokeEffects->SmokeEffect.System);
		}
	}
	UE_LOG(LogTerExperience, Log, TEXT("DRONE PRELOAD: collected %d Niagara systems from loaded BP defaults."), OutSystems.Num() - Before);
}

void UTerGameFeatureAction_PreloadDroneAssets::CollectRenderWarmup(AActor* Owner,
	TArray<TObjectPtr<UPrimitiveComponent>>& OutComponents, TArray<TObjectPtr<UMaterialInterface>>& OutMaterials) const
{
	using namespace TerDronePreloadPrivate;
	const int32 Before = OutComponents.Num();
	TArray<TObjectPtr<UTexture2D>> DissolveTextures;
	for (const TSoftClassPtr<APawn>& Reference : GetEnemyClasses())
	{
		UClass* Class = Reference.Get();
		if (!Class) continue;
		const ATerStrafeDrone* Drone = Cast<ATerStrafeDrone>(Class->GetDefaultObject());
		if (Drone) GatherDissolveOnlyTextures(Drone->CorpseDissolve, Drone->CorpseDissolveMaterial, DissolveTextures);
		if (const UTerDroneCarrierDeathComponent* Death = AActor::GetActorClassDefaultComponent<UTerDroneCarrierDeathComponent>(Class))
			GatherDissolveOnlyTextures(Death->CorpseDissolve, Death->CorpseDissolveMaterial, DissolveTextures);
		TArray<UClass*> Classes;
		GatherClasses(Class, Classes);
		for (UClass* Part : Classes)
		{
			TArray<const UMeshComponent*> Meshes;
			AActor::GetActorClassDefaultComponents<UMeshComponent>(Part, Meshes);
			for (const UMeshComponent* Source : Meshes)
			{
				AddComponent(Owner, Source, nullptr, OutComponents, OutMaterials);
				// 시체 디졸브 변형은 드론 본체(적 클래스 자신)의 스켈레탈 메시에만 쓴다.
				if (Drone && Part == Class && Source->IsA<USkeletalMeshComponent>())
					AddComponent(Owner, Source, &Drone->CorpseDissolve, OutComponents, OutMaterials);
			}
		}
		if (const UTerDroneCarrierDeathComponent* Death = AActor::GetActorClassDefaultComponent<UTerDroneCarrierDeathComponent>(Class))
		{
			const UStaticMeshComponent* Body = AActor::GetActorClassDefaultComponentByName<UStaticMeshComponent>(Class, Death->BodyComponentName);
			if (!Body || Death->ShellChunkMeshes.IsEmpty()) continue;
			UMaterialInterface* Interior = Death->CoreMaterial;
			UMaterialInterface* Cut = nullptr;
			if (const UStaticMesh* First = Death->ShellChunkMeshes[0])
			{
				for (const FStaticMaterial& Slot : First->GetStaticMaterials())
				{
					if (!Interior && Slot.MaterialSlotName == Death->InteriorSlotName) Interior = Slot.MaterialInterface;
					if (Slot.MaterialSlotName == Death->CutSlotName) Cut = Slot.MaterialInterface;
				}
			}
			// bOwn: 슬롯 머티리얼을 그대로 쓰는 조각(동력 코어). 나머지 슬롯은 본체 헐 머티리얼로 바뀐다.
			auto AddPiece = [&](UStaticMesh* Asset, bool bCore, bool bOwn)
			{
				if (!Asset) return;
				TArray<UMaterialInterface*> Materials;
				for (const FStaticMaterial& Slot : Asset->GetStaticMaterials())
				{
					Materials.Add(bCore || Slot.MaterialSlotName == Death->InteriorSlotName ? Interior :
						Slot.MaterialSlotName == Death->CutSlotName ? Cut : bOwn ? Slot.MaterialInterface.Get() : Body->GetMaterial(0));
				}
				for (const FTerDroneCorpseDissolve* Dissolve : { static_cast<const FTerDroneCorpseDissolve*>(nullptr), &Death->CorpseDissolve })
				{
					UStaticMeshComponent* Mesh = CreateWarmupMesh<UStaticMeshComponent>(Owner);
					Mesh->SetMobility(EComponentMobility::Movable);
					Mesh->SetStaticMesh(Asset);
					RegisterMesh(Mesh, Materials, Dissolve, OutComponents, OutMaterials);
				}
			};
			for (UStaticMesh* Mesh : Death->ShellChunkMeshes) AddPiece(Mesh, false, false);
			for (UStaticMesh* Mesh : Death->ArmorPanelMeshes) AddPiece(Mesh, false, false);
			for (UStaticMesh* Mesh : Death->InnerShellMeshes) AddPiece(Mesh, false, false);
			AddPiece(Death->CoreMesh, true, false);
			for (UStaticMesh* Mesh : Death->FloorPieceMeshes) AddPiece(Mesh, false, false);
			for (UStaticMesh* Mesh : Death->CeilingPieceMeshes) AddPiece(Mesh, false, false);
			AddPiece(Death->PowerCoreMesh, false, true);
			if (Death->DebrisLightningMesh && Death->DebrisLightningMaterial)
			{
				USplineMeshComponent* Beam = CreateWarmupMesh<USplineMeshComponent>(Owner);
				Beam->SetStaticMesh(Death->DebrisLightningMesh);
				RegisterMesh(Beam, { Death->DebrisLightningMaterial.Get() }, nullptr, OutComponents, OutMaterials);
			}
		}
	}
	// 경험 매니저의 텍스처 스트리밍 대기가 이 요청까지 기다리므로, 첫 디졸브가 저해상도 패턴으로 시작하지 않는다.
	for (UTexture2D* Texture : DissolveTextures)
	{
		Texture->bForceMiplevelsToBeResident = true;
		ResidentDissolveTextures.AddUnique(Texture);
	}
	UE_LOG(LogTerExperience, Log, TEXT("DRONE PRELOAD: collected %d mesh/material combinations (skeletal, instanced scan, child actors, corpse variants, spline lightning); %d dissolve-only textures kept resident."),
		OutComponents.Num() - Before, DissolveTextures.Num());
}

void UTerGameFeatureAction_PreloadDroneAssets::OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context)
{
	for (UTexture2D* Texture : ResidentDissolveTextures)
	{
		if (Texture) Texture->bForceMiplevelsToBeResident = false;
	}
	ResidentDissolveTextures.Reset();
	Super::OnGameFeatureDeactivating(Context);
}
