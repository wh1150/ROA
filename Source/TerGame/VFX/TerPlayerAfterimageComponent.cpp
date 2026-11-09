#include "VFX/TerPlayerAfterimageComponent.h"

#include "Character/TerPresentationMesh.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"

#if WITH_EDITOR
#include "Animation/AnimSingleNodeInstance.h"
#include "EngineGlobals.h"
#include "GameTime.h"
#endif

UTerPlayerAfterimageComponent::UTerPlayerAfterimageComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
#if WITH_EDITOR
	bTickInEditor = true;
#endif
	AfterimageMesh = TSoftObjectPtr<USkeletalMesh>(
		FSoftObjectPath(TEXT("/Game/CyberPunk_SchoolGirl/Meshes/SK_Complete.SK_Complete")));
}

void UTerPlayerAfterimageComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer || AfterimageMesh.IsNull())
	{
		return;
	}

	if (AfterimageMesh.IsValid())
	{
		InitializePool();
	}
	else
	{
		MeshLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			AfterimageMesh.ToSoftObjectPath(), FStreamableDelegate::CreateUObject(this, &ThisClass::InitializePool));
	}
}

void UTerPlayerAfterimageComponent::InitializePool()
{
	USkeletalMesh* MeshAsset = AfterimageMesh.Get();
	const UWorld* World = GetWorld();
	if (!IsRegistered() || !World || (!HasBegunPlay() && World->WorldType != EWorldType::EditorPreview)
		|| !MeshAsset || !Pool.IsEmpty())
	{
		return;
	}

	const int32 Capacity = FMath::Max(1, PoolSize);
	Pool.Reserve(Capacity);
	for (int32 Index = 0; Index < Capacity; ++Index)
	{
		UPoseableMeshComponent* Mesh = NewObject<UPoseableMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		// Persona destroys preview-mesh children when changing animation assets.
		if (World->WorldType != EWorldType::EditorPreview)
		{
			Mesh->SetupAttachment(GetOwner()->GetRootComponent());
		}
		Mesh->SetAbsolute(true, true, true);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetSkinnedAssetAndUpdate(MeshAsset);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->bPerBoneMotionBlur = false;
		Mesh->SetVisibility(false);
		Mesh->PrimaryComponentTick.bStartWithTickEnabled = false;
		Mesh->RegisterComponent();
		Mesh->SetComponentTickEnabled(false);
		if (AfterimageMaterial)
		{
			for (int32 MaterialIndex = 0; MaterialIndex < Mesh->GetNumMaterials(); ++MaterialIndex)
			{
				Mesh->SetMaterial(MaterialIndex, AfterimageMaterial);
			}
		}
		FTerAfterimageSlot& Slot = Pool.AddDefaulted_GetRef();
		Slot.Mesh = Mesh;
		Slot.AppliedMaterial = AfterimageMaterial;
	}
}

bool UTerPlayerAfterimageComponent::BeginAfterimageWindow(
	const UObject* Requester, float SpawnInterval, float Lifetime, UMaterialInterface* MaterialOverride)
{
	const UWorld* World = GetWorld();
	if (!World || (!HasBegunPlay() && World->WorldType != EWorldType::EditorPreview)
		|| GetNetMode() == NM_DedicatedServer || !IsValid(Requester)
		|| !FMath::IsFinite(SpawnInterval) || SpawnInterval <= 0.0f
		|| !FMath::IsFinite(Lifetime) || Lifetime <= 0.0f)
	{
		return false;
	}

	USkeletalMeshComponent* PresentationMesh = World->WorldType == EWorldType::EditorPreview
		? SourceMesh.Get() : TerPresentationMesh::Find(GetOwner());
	if (!IsValid(PresentationMesh) || !PresentationMesh->IsRegistered())
	{
		return false;
	}

	if (SourceMesh.Get() != PresentationMesh)
	{
		if (USkeletalMeshComponent* PreviousSource = SourceMesh.Get())
		{
			RemoveTickPrerequisiteComponent(PreviousSource);
		}
		SourceMesh = PresentationMesh;
		AddTickPrerequisiteComponent(PresentationMesh);
	}

	Windows.RemoveAll([Requester](const FTerAfterimageWindow& Window) { return Window.Requester == Requester; });
	FTerAfterimageWindow& Window = Windows.AddDefaulted_GetRef();
	Window.Requester = Requester;
	Window.MaterialOverride = MaterialOverride;
	Window.SpawnInterval = SpawnInterval;
	Window.Lifetime = Lifetime;
	Window.NextSpawnTime = GetAfterimageTime();
	SetComponentTickEnabled(true);
	return true;
}

void UTerPlayerAfterimageComponent::EndAfterimageWindow(const UObject* Requester)
{
	Windows.RemoveAll([Requester](const FTerAfterimageWindow& Window) { return Window.Requester == Requester; });
}

bool UTerPlayerAfterimageComponent::PlayAfterimages(float Duration, float SpawnInterval, float Lifetime, bool bUseRealTime)
{
	if (!FMath::IsFinite(Duration) || Duration <= 0.0f || !BeginAfterimageWindow(this, SpawnInterval, Lifetime))
	{
		return false;
	}
	FTerAfterimageWindow& Window = Windows.Last();
	Window.bUseRealTime = bUseRealTime;
	Window.NextSpawnTime = bUseRealTime ? GetWorld()->GetRealTimeSeconds() : GetAfterimageTime();
	Window.EndTime = Window.NextSpawnTime + Duration;
	return true;
}

void UTerPlayerAfterimageComponent::StopAfterimages()
{
	EndAfterimageWindow(this);
}

double UTerPlayerAfterimageComponent::GetAfterimageTime() const
{
#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		// Realtime animation editor viewports use app time for material Time nodes.
		return FGameTime::GetTimeSinceAppStart().GetWorldTimeSeconds();
	}
#endif
	return GetWorld()->GetTimeSeconds();
}

#if WITH_EDITOR
void UTerPlayerAfterimageComponent::UpdatePreviewWindow(USkeletalMeshComponent* PreviewMesh,
	const UObject* Requester, float SpawnInterval, float Lifetime, UMaterialInterface* MaterialOverride)
{
	if (!IsValid(PreviewMesh) || !PreviewMesh->IsRegistered() || !GetWorld()
		|| GetWorld()->WorldType != EWorldType::EditorPreview || !PreviewMesh->GetSkeletalMeshAsset())
	{
		return;
	}
	if (SourceMesh.Get() != PreviewMesh || AfterimageMesh.Get() != PreviewMesh->GetSkeletalMeshAsset())
	{
		ResetAfterimages();
		AfterimageMesh = PreviewMesh->GetSkeletalMeshAsset();
		SourceMesh = PreviewMesh;
		AddTickPrerequisiteComponent(PreviewMesh);
		InitializePool();
	}
	const UAnimSingleNodeInstance* Animation = PreviewMesh->GetSingleNodeInstance();
	if (!Animation || !Animation->IsPlaying())
	{
		EndAfterimageWindow(Requester);
		return;
	}
	FTerAfterimageWindow* Window = Windows.FindByPredicate([Requester](const FTerAfterimageWindow& Candidate)
	{
		return Candidate.Requester == Requester;
	});
	if (!Window)
	{
		if (!BeginAfterimageWindow(Requester, SpawnInterval, Lifetime, MaterialOverride))
		{
			return;
		}
		Window = &Windows.Last();
	}
	Window->LastPreviewUpdateFrame = GFrameCounter;
}
#endif

void UTerPlayerAfterimageComponent::TickComponent(
	float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const double Now = GetAfterimageTime();
	const double RealNow = GetWorld()->GetRealTimeSeconds();
	bool bHasActiveAfterimages = false;
	for (FTerAfterimageSlot& Slot : Pool)
	{
		if (Slot.ExpireTime < 0.0)
		{
			continue;
		}
		if (!IsValid(Slot.Mesh) || !Slot.Mesh->IsRegistered())
		{
			Slot.ExpireTime = -1.0;
			continue;
		}
		if ((Slot.bUseRealTime ? RealNow : Now) >= Slot.ExpireTime)
		{
			Slot.Mesh->SetVisibility(false);
			Slot.ExpireTime = -1.0;
		}
		else
		{
			bHasActiveAfterimages = true;
			if (Slot.bUseRealTime)
			{
				// Keep the shared material's game-time clock aligned with real snapshot age.
				Slot.Mesh->SetCustomPrimitiveDataFloat(0, static_cast<float>(Now - (RealNow - Slot.SpawnTime)));
			}
		}
	}

	Windows.RemoveAll([Now, RealNow](const FTerAfterimageWindow& Window)
	{
		const double WindowNow = Window.bUseRealTime ? RealNow : Now;
		return !Window.Requester.IsValid() || (Window.EndTime >= 0.0 && WindowNow >= Window.EndTime);
	});
#if WITH_EDITOR
	if (GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		const UAnimSingleNodeInstance* Animation = SourceMesh.IsValid() ? SourceMesh->GetSingleNodeInstance() : nullptr;
		if (!Animation || !Animation->IsPlaying())
		{
			Windows.Reset();
		}
		else
		{
			Windows.RemoveAll([](const FTerAfterimageWindow& Window)
			{
				return GFrameCounter > Window.LastPreviewUpdateFrame + 1;
			});
		}
	}
#endif
	if (!SourceMesh.IsValid() || !SourceMesh->IsRegistered())
	{
		Windows.Reset();
	}
	if (!Windows.IsEmpty() && !Pool.IsEmpty())
	{
		// The most recently started window controls emission while windows overlap.
		FTerAfterimageWindow& Window = Windows.Last();
		const double WindowNow = Window.bUseRealTime ? RealNow : Now;
		if (WindowNow >= Window.NextSpawnTime)
		{
			CaptureAfterimage(Now, Window.Lifetime, Window.MaterialOverride.Get(), Window.bUseRealTime);
			Window.NextSpawnTime = WindowNow + Window.SpawnInterval;
		}
	}

	if (Windows.IsEmpty() && !bHasActiveAfterimages)
	{
		SetComponentTickEnabled(false);
	}
}

void UTerPlayerAfterimageComponent::CaptureAfterimage(
	double Now, float Lifetime, UMaterialInterface* MaterialOverride, bool bUseRealTime)
{
	USkeletalMeshComponent* Source = SourceMesh.Get();
	USkeletalMesh* SourceAsset = Source ? Source->GetSkeletalMeshAsset() : nullptr;
	if (!SourceAsset || Source->GetBoneSpaceTransforms().Num() != SourceAsset->GetRefSkeleton().GetNum())
	{
		return;
	}

	FTerAfterimageSlot* SelectedSlot = nullptr;
	for (FTerAfterimageSlot& Slot : Pool)
	{
		if (!IsValid(Slot.Mesh) || !Slot.Mesh->IsRegistered())
		{
			continue;
		}
		if (Slot.ExpireTime < 0.0)
		{
			SelectedSlot = &Slot;
			break;
		}
		if (!SelectedSlot || Slot.SpawnTime < SelectedSlot->SpawnTime)
		{
			SelectedSlot = &Slot;
		}
	}
	if (!SelectedSlot)
	{
		return;
	}

	UPoseableMeshComponent* Mesh = SelectedSlot->Mesh;
	Mesh->SetVisibility(false);
	UMaterialInterface* Material = MaterialOverride ? MaterialOverride : AfterimageMaterial.Get();
	if (SelectedSlot->AppliedMaterial != Material)
	{
		for (int32 MaterialIndex = 0; MaterialIndex < Mesh->GetNumMaterials(); ++MaterialIndex)
		{
			Mesh->SetMaterial(MaterialIndex, Material);
		}
		SelectedSlot->AppliedMaterial = Material;
	}
	Mesh->SetWorldTransform(Source->GetComponentTransform());
	Mesh->CopyPoseFromSkeletalComponent(Source);
	// Pooled meshes never tick; finalize the captured pose before making it visible.
	Mesh->RefreshBoneTransforms();
	// Shared afterimage material: CPD 0 = game-time start, CPD 1 = lifetime in seconds.
	Mesh->SetCustomPrimitiveDataFloat(0, static_cast<float>(Now));
	Mesh->SetCustomPrimitiveDataFloat(1, Lifetime);
	static const FName HeadBone(TEXT("head"));
	static const FName LeftFootBone(TEXT("foot_l"));
	static const FName RightFootBone(TEXT("foot_r"));
	const FVector FeetPosition = (Mesh->GetBoneLocation(LeftFootBone) + Mesh->GetBoneLocation(RightFootBone)) * 0.5;
	const FVector FeetToHead = Mesh->GetBoneLocation(HeadBone) - FeetPosition;
	// CPD 2-4 = feet origin, 6-8 = projection axis; vector parameters reserve four floats each.
	Mesh->SetCustomPrimitiveDataVector3(2, FeetPosition);
	Mesh->SetCustomPrimitiveDataVector3(6, FeetToHead / FMath::Max(FeetToHead.SizeSquared(), 1.0));
	Mesh->SetVisibility(true);
	SelectedSlot->SpawnTime = GetWorld()->GetRealTimeSeconds();
	SelectedSlot->ExpireTime = (bUseRealTime ? SelectedSlot->SpawnTime : Now) + Lifetime;
	SelectedSlot->bUseRealTime = bUseRealTime;
}

void UTerPlayerAfterimageComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetAfterimages();
	Super::EndPlay(EndPlayReason);
}

void UTerPlayerAfterimageComponent::OnUnregister()
{
#if WITH_EDITOR
	if (GetWorld() && GetWorld()->WorldType == EWorldType::EditorPreview)
	{
		ResetAfterimages();
	}
#endif
	Super::OnUnregister();
}

void UTerPlayerAfterimageComponent::ResetAfterimages()
{
	SetComponentTickEnabled(false);
	Windows.Reset();
	if (USkeletalMeshComponent* Source = SourceMesh.Get())
	{
		RemoveTickPrerequisiteComponent(Source);
	}
	SourceMesh.Reset();
	if (MeshLoadHandle)
	{
		MeshLoadHandle->CancelHandle();
		MeshLoadHandle.Reset();
	}
	for (FTerAfterimageSlot& Slot : Pool)
	{
		if (IsValid(Slot.Mesh))
		{
			Slot.Mesh->DestroyComponent();
		}
	}
	Pool.Reset();
}
