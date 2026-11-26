#include "World/Progress/TerWorldProgressComponent.h"

#if WITH_EDITOR
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/DataValidation.h"
#include "UObject/ObjectSaveContext.h"
#include "Interaction/TerInteractableActor.h"
#include "Interaction/Action/TerInteractionAction_Rest.h"
#include "PropertyPairsMap.h"

void UTerWorldProgressComponent::GetActorDescProperties(FPropertyPairsMap& PropertyPairsMap) const
{
	Super::GetActorDescProperties(PropertyPairsMap);
	const ATerInteractableActor* Actor = Cast<ATerInteractableActor>(GetOwner());
	if (!Actor)
	{
		return;
	}

	bool bIsRest = false;
	for (const UTerInteractionAction* Action : Actor->GetConfiguredInteractionActions())
	{
		if (IsValid(Action) && Action->IsA<UTerInteractionAction_Rest>())
		{
			bIsRest = true;
			break;
		}
	}
	// An explicit negative distinguishes a saved non-rest participant from old metadata.
	PropertyPairsMap.AddProperty(TEXT("Ter.RestCatalog.Kind"), bIsRest ? FName(TEXT("Rest")) : FName(TEXT("Other")));
}

void UTerWorldProgressComponent::SyncEditorIdentity()
{
	AActor* Owner = GetOwner();
	if (IsTemplate() || !Owner || Owner->IsTemplate())
	{
		PersistentId = FGuid();
		return;
	}
	const UWorld* World = GetWorld();
	if (!World || Owner->HasAnyFlags(RF_Transient) || !Owner->GetLevel())
	{
		return;
	}

	// Inactive worlds are also saved by cook. Play worlds only repair empty placed IDs.
	const bool bEditorWorld = World->WorldType == EWorldType::Editor || World->WorldType == EWorldType::Inactive;
	if (!bEditorWorld)
	{
		const bool bPlaced = Owner->HasAnyFlags(RF_WasLoaded) || bDuplicatedForPIE || Owner->IsNetStartupActor();
		if (!World->IsGameWorld() || !bPlaced || PersistentId.IsValid())
		{
			return;
		}
	}

	const FGuid& ActorGuid = Owner->GetActorGuid();
	if (ActorGuid.IsValid() && PersistentId != ActorGuid)
	{
		PersistentId = ActorGuid;
	}
	// Saving the level persists this value. Reconstruction/map load must not dirty the package.
}

void UTerWorldProgressComponent::PreSave(FObjectPreSaveContext SaveContext)
{
	SyncEditorIdentity();
	Super::PreSave(SaveContext);
}

void UTerWorldProgressComponent::PostEditImport()
{
	Super::PostEditImport();
	SyncEditorIdentity();
}

EDataValidationResult UTerWorldProgressComponent::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);
	if (!CompletionKind.IsValid())
	{
		Context.AddError(FText::FromString(FString::Printf(TEXT("%s: CompletionKind가 비어 있습니다."), *GetPathName())));
		Result = EDataValidationResult::Invalid;
	}
	const AActor* Owner = GetOwner();
	if (IsTemplate() || !Owner || Owner->IsTemplate() || !Owner->GetLevel()) return Result;
	if (!PersistentId.IsValid())
	{
		Context.AddError(FText::FromString(FString::Printf(TEXT("%s: 영구 GUID가 없습니다. 레벨을 다시 저장하세요."), *Owner->GetPathName())));
		return EDataValidationResult::Invalid;
	}
	for (const AActor* Actor : Owner->GetLevel()->Actors)
	{
		if (!IsValid(Actor)) continue;
		TInlineComponentArray<UTerWorldProgressComponent*> Components;
		Actor->GetComponents(Components);
		for (const UTerWorldProgressComponent* Other : Components)
		{
			if (Other == this) continue;
			if (Actor == Owner && Other->CompletionKind == CompletionKind)
			{
				Context.AddError(FText::FromString(FString::Printf(TEXT("%s: CompletionKind '%s'인 진행도 컴포넌트가 중복됩니다."),
					*Owner->GetPathName(), *CompletionKind.ToString())));
				return EDataValidationResult::Invalid;
			}
			if (Actor != Owner && Other->PersistentId == PersistentId)
			{
				Context.AddError(FText::FromString(FString::Printf(TEXT("%s: 영구 GUID %s가 %s와 중복됩니다."),
					*Owner->GetPathName(), *PersistentId.ToString(), *Actor->GetPathName())));
				return EDataValidationResult::Invalid;
			}
		}
	}
	return Result;
}
#endif
