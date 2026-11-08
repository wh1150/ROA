#include "Cinematic/TerCinematicEffectsComponent.h"

#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

UTerCinematicEffectsComponent::UTerCinematicEffectsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerCinematicEffectsComponent::OnRegister()
{
	Super::OnRegister();
	bEffectsActive = true;
	PreloadWaveOriginCollection();
	if (bCinematicMaskEnabled)
	{
		SetCinematicMaskEnabled(true);
	}
}

void UTerCinematicEffectsComponent::OnUnregister()
{
	ReleaseResources();
	Super::OnUnregister();
}

void UTerCinematicEffectsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseResources();
	Super::EndPlay(EndPlayReason);
}

void UTerCinematicEffectsComponent::SetCinematicMaskEnabled(bool bEnabled)
{
	bCinematicMaskEnabled = bEnabled;
	if (!bEnabled)
	{
		RestoreMask();
		return;
	}

	AActor* Owner = GetOwner();
	if (!bEffectsActive || !IsValid(Owner) || !IsRegistered())
	{
		return;
	}

	if (!MaskedMesh.IsValid())
	{
		UMeshComponent* Mesh = nullptr;
		if (ACharacter* Character = Cast<ACharacter>(Owner))
		{
			Mesh = Character->GetMesh();
		}
		else
		{
			Mesh = Owner->FindComponentByClass<UMeshComponent>();
		}
		if (!IsValid(Mesh))
		{
			return;
		}

		MaskedMesh = Mesh;
		PreviousStencil = Mesh->CustomDepthStencilValue;
		bPreviousCustomDepth = Mesh->bRenderCustomDepth;
		WaveOrigin = Owner->GetActorLocation();
		Mesh->SetCustomDepthStencilValue(FMath::Clamp(MaskStencil, 0, 255));
		Mesh->SetRenderCustomDepth(true);

		PreloadWaveOriginCollection();
		WriteWaveOrigin();
	}
}

void UTerCinematicEffectsComponent::PreloadWaveOriginCollection()
{
	if (!bEffectsActive || !GetWorld() || !IsRegistered() || WaveOriginCollection.IsNull()
		|| WaveOriginCollection.IsValid() || CollectionLoad.IsValid())
	{
		return;
	}

	CollectionLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		WaveOriginCollection.ToSoftObjectPath(), FStreamableDelegate::CreateWeakLambda(this, [this]()
		{
			WriteWaveOrigin();
		}));
}

void UTerCinematicEffectsComponent::WriteWaveOrigin()
{
	UWorld* World = GetWorld();
	UMaterialParameterCollection* Collection = WaveOriginCollection.Get();
	if (!bEffectsActive || !IsRegistered() || !World || !Collection || WaveOriginParameter.IsNone()
		|| !bCinematicMaskEnabled || !MaskedMesh.IsValid())
	{
		return;
	}

	if (UMaterialParameterCollectionInstance* Instance = World->GetParameterCollectionInstance(Collection))
	{
		Instance->SetVectorParameterValue(WaveOriginParameter, FLinearColor(WaveOrigin.X, WaveOrigin.Y, WaveOrigin.Z));
	}
}

void UTerCinematicEffectsComponent::RestoreMask()
{
	if (UMeshComponent* Mesh = MaskedMesh.Get())
	{
		Mesh->SetCustomDepthStencilValue(PreviousStencil);
		Mesh->SetRenderCustomDepth(bPreviousCustomDepth);
	}
	MaskedMesh.Reset();
}

void UTerCinematicEffectsComponent::ReleaseResources()
{
	bEffectsActive = false;
	if (CollectionLoad.IsValid())
	{
		CollectionLoad->CancelHandle();
		CollectionLoad.Reset();
	}
	RestoreMask();
}
