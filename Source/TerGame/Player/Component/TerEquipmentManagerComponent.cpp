// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerEquipmentManagerComponent.h"

#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Items/Equipment/TerEquipmentDefinition.h"
#include "Player/Component/TerPresentationComponent.h"
#include "System/TerAssetManager.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerEquipmentManagerComponent)

bool UTerEquipmentManagerComponent::ApplyEquipmentDefinition(
	const ETerEquipmentSlot EquipmentSlot,
	const UTerEquipmentDefinition* EquipmentDefinition)
{
	if (EquipmentSlot == ETerEquipmentSlot::None || !EquipmentDefinition)
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply equipment presentation: slot or definition is invalid."));
		return false;
	}

	const FPrimaryAssetId EquipmentDefinitionId = EquipmentDefinition->GetPrimaryAssetId();
	if (!EquipmentDefinitionId.IsValid())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply equipment presentation '%s': the definition has no valid PrimaryAssetId."), *GetNameSafe(EquipmentDefinition));
		return false;
	}

	CancelEquipmentLoad(EquipmentSlot);
	EquipmentDefinitions.Add(EquipmentSlot, EquipmentDefinition);
	uint32& LoadRevision = EquipmentLoadRevisions.FindOrAdd(EquipmentSlot);
	++LoadRevision;

	// The PlayerState state changes immediately. Do not leave the previous pawn visual visible
	// while the replacement definition's bundle is loading.
	if (UTerPresentationComponent* PresentationComponent = GetCurrentPresentationComponent())
	{
		PresentationComponent->ClearEquipmentVisual(EquipmentSlot);
	}

	TArray<FName> BundlesToLoad;
	BundlesToLoad.Add(FTerBundles::Equipped);
	TSharedPtr<FStreamableHandle> LoadHandle = UTerAssetManager::Get().LoadPrimaryAsset(
		EquipmentDefinitionId,
		BundlesToLoad,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleEquipmentDefinitionLoaded, EquipmentSlot, LoadRevision));
	EquipmentLoadHandles.Add(EquipmentSlot, LoadHandle);

	return true;
}

bool UTerEquipmentManagerComponent::ClearEquipment(const ETerEquipmentSlot EquipmentSlot)
{
	if (!EquipmentDefinitions.Remove(EquipmentSlot))
	{
		return false;
	}

	CancelEquipmentLoad(EquipmentSlot);
	++EquipmentLoadRevisions.FindOrAdd(EquipmentSlot);

	UTerPresentationComponent* PresentationComponent = GetCurrentPresentationComponent();
	if (PresentationComponent)
	{
		PresentationComponent->ClearEquipmentVisual(EquipmentSlot);
	}

	return true;
}

const UTerEquipmentDefinition* UTerEquipmentManagerComponent::GetEquipmentDefinition(const ETerEquipmentSlot EquipmentSlot) const
{
	const TObjectPtr<const UTerEquipmentDefinition>* EquipmentDefinition = EquipmentDefinitions.Find(EquipmentSlot);
	return EquipmentDefinition ? *EquipmentDefinition : nullptr;
}

void UTerEquipmentManagerComponent::RefreshEquipmentPresentation()
{
	for (const TPair<ETerEquipmentSlot, TObjectPtr<const UTerEquipmentDefinition>>& Pair : EquipmentDefinitions)
	{
		const TSharedPtr<FStreamableHandle>* LoadHandle = EquipmentLoadHandles.Find(Pair.Key);
		if (!LoadHandle || !LoadHandle->IsValid() || (*LoadHandle)->HasLoadCompleted())
		{
			ApplyLoadedEquipmentDefinition(Pair.Key, Pair.Value);
		}
	}
}

void UTerEquipmentManagerComponent::HandleEquipmentDefinitionLoaded(
	const ETerEquipmentSlot EquipmentSlot,
	const uint32 LoadRevision)
{
	const uint32* CurrentLoadRevision = EquipmentLoadRevisions.Find(EquipmentSlot);
	if (!CurrentLoadRevision || *CurrentLoadRevision != LoadRevision)
	{
		return;
	}

	const UTerEquipmentDefinition* EquipmentDefinition = GetEquipmentDefinition(EquipmentSlot);
	if (EquipmentDefinition)
	{
		ApplyLoadedEquipmentDefinition(EquipmentSlot, EquipmentDefinition);
	}
}

bool UTerEquipmentManagerComponent::ApplyLoadedEquipmentDefinition(
	const ETerEquipmentSlot EquipmentSlot,
	const UTerEquipmentDefinition* EquipmentDefinition)
{
	UTerPresentationComponent* PresentationComponent = GetCurrentPresentationComponent();
	if (!PresentationComponent)
	{
		return false;
	}

	UStaticMesh* PresentationMesh = EquipmentDefinition ? EquipmentDefinition->PresentationMesh.Get() : nullptr;
	if (!PresentationMesh)
	{
		UE_LOG(
			LogTer,
			Warning,
			TEXT("Cannot apply equipment presentation '%s': PresentationMesh is not loaded after the Equipped bundle request."),
			*GetNameSafe(EquipmentDefinition));
		return false;
	}

	return PresentationComponent->SetEquipmentVisual(
		EquipmentSlot,
		PresentationMesh,
		EquipmentDefinition->StowedSocketName,
		EquipmentDefinition->StowedRelativeTransform,
		EquipmentDefinition->ActionSocketName,
		EquipmentDefinition->ActionRelativeTransform);
}

void UTerEquipmentManagerComponent::CancelEquipmentLoad(const ETerEquipmentSlot EquipmentSlot)
{
	if (TSharedPtr<FStreamableHandle>* LoadHandle = EquipmentLoadHandles.Find(EquipmentSlot))
	{
		if (LoadHandle->IsValid())
		{
			(*LoadHandle)->CancelHandle();
			(*LoadHandle)->ReleaseHandle();
		}
		EquipmentLoadHandles.Remove(EquipmentSlot);
	}
}

UTerPresentationComponent* UTerEquipmentManagerComponent::GetCurrentPresentationComponent() const
{
	const APlayerState* PlayerState = Cast<APlayerState>(GetOwner());
	APawn* CurrentPawn = PlayerState ? PlayerState->GetPawn() : nullptr;
	return CurrentPawn ? CurrentPawn->FindComponentByClass<UTerPresentationComponent>() : nullptr;
}
