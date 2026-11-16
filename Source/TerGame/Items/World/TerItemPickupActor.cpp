#include "Items/World/TerItemPickupActor.h"

#include "Character/TerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Interaction/Action/TerInteractionAction_Pickup.h"
#include "Items/Fragment/TerItemFragment_Pickup.h"
#include "Items/TerItemDefinition.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemPickupActor)

#define LOCTEXT_NAMESPACE "TerItemPickupActor"

ATerItemPickupActor::ATerItemPickupActor()
{
	WorldMeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WorldMeshComponent"));
	WorldMeshComponent->SetupAttachment(GetRootComponent());
	WorldMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	NiagaraComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("NiagaraComponent"));
	NiagaraComponent->SetupAttachment(WorldMeshComponent);
	NiagaraComponent->SetAutoActivate(false);

	UTerInteractionAction_Pickup* PickupAction = CreateDefaultSubobject<UTerInteractionAction_Pickup>(TEXT("PickupAction"));
	Actions.Add(PickupAction);
}

void ATerItemPickupActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyDefinitionPresentation();
}

void ATerItemPickupActor::BeginPlay()
{
	Super::BeginPlay();
	SyncDefinitionText();

	if (!IsValid(ItemDefinition) || Quantity < 1)
	{
		UE_LOG(LogTer, Warning, TEXT("Pickup '%s' has invalid placed data: Definition='%s', Quantity=%d."),
			*GetPathName(), *GetNameSafe(ItemDefinition), Quantity);
	}

	if (NiagaraComponent && NiagaraComponent->GetAsset())
	{
		NiagaraComponent->Activate(true);
	}
}

void ATerItemPickupActor::GetInteractionOptions_Implementation(
	const ATerCharacter* Interactor,
	TArray<FTerInteractionOption>& OutOptions) const
{
	Super::GetInteractionOptions_Implementation(Interactor, OutOptions);
	const UTerItemFragment_Pickup* PickupFragment = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_Pickup>()
		: nullptr;

	for (FTerInteractionOption& Option : OutOptions)
	{
		const UTerInteractionAction_Pickup* PickupAction = Cast<UTerInteractionAction_Pickup>(Option.Action);
		if (!PickupAction)
		{
			continue;
		}

		if (Quantity > 1)
		{
			const FText QuantityName = FText::Format(
				LOCTEXT("QuantityNameFormat", "{0} x{1}"),
				ItemDefinition ? ItemDefinition->GetDisplayName() : FText::GetEmpty(),
				FText::AsNumber(Quantity));
			Option.Prompt = FText::Format(LOCTEXT("PromptFormat", "{0} {1}"), QuantityName, PickupAction->GetVerb());
		}

		if (Option.Montage)
		{
			continue;
		}

		if (PickupFragment)
		{
			switch (PickupFragment->MontagePolicy)
			{
			case ETerPickupMontagePolicy::Override:
				Option.Montage = PickupFragment->MontageOverride;
				continue;
			case ETerPickupMontagePolicy::None:
				Option.Montage = nullptr;
				continue;
			case ETerPickupMontagePolicy::UseCommon:
			default:
				break;
			}
		}

		Option.Montage = Interactor ? Interactor->GetCommonPickupMontage() : nullptr;
	}
}

void ATerItemPickupActor::SetPickupAvailable(const bool bAvailable)
{
	if (!HasAuthority()) return;
	bPickupAvailable = bAvailable;
	SetActorHiddenInGame(!bAvailable);
	SetActorEnableCollision(bAvailable);
	if (NiagaraComponent && NiagaraComponent->GetAsset())
	{
		if (bAvailable) NiagaraComponent->Activate();
		else NiagaraComponent->Deactivate();
	}
}

void ATerItemPickupActor::NotifyCollected(ATerCharacter* Interactor)
{
	if (!HasAuthority() || !bPickupAvailable)
	{
		return;
	}
	SetPickupAvailable(false);
	FGameplayEventData Event;
	Event.Target = this;
	Event.Instigator = Interactor;
	UTerPlayerEventLibrary::SendPlayerGameplayEvent(Interactor, TerPlayerEventTags::Item_PickedUp, Event);
	OnCollected(Interactor);
}

void ATerItemPickupActor::OnCollected_Implementation(ATerCharacter* Interactor)
{
	Destroy();
}

ATerItemPickupActor* ATerItemPickupActor::SpawnPickup(
	UObject* WorldContextObject,
	TSubclassOf<ATerItemPickupActor> PickupActorClass,
	UTerItemDefinition* InItemDefinition,
	const int32 InQuantity,
	const FTransform& SpawnTransform)
{
	if (!IsValid(InItemDefinition) || InQuantity <= 0 || !GEngine)
	{
		return nullptr;
	}

	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull);
	if (!World || !World->GetAuthGameMode())
	{
		return nullptr;
	}

	UClass* ActorClass = PickupActorClass ? PickupActorClass.Get() : StaticClass();
	ATerItemPickupActor* PickupActor = World->SpawnActorDeferred<ATerItemPickupActor>(
		ActorClass,
		SpawnTransform,
		nullptr,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!PickupActor)
	{
		return nullptr;
	}

	PickupActor->ItemDefinition = InItemDefinition;
	PickupActor->Quantity = InQuantity;
	AActor* FinishedActor = UGameplayStatics::FinishSpawningActor(PickupActor, SpawnTransform);
	if (!IsValid(FinishedActor))
	{
		return nullptr;
	}
	PickupActor->SetLifeSpan(0.0f);
	return PickupActor;
}

void ATerItemPickupActor::ApplyDefinitionPresentation()
{
	SyncDefinitionText();

	const UTerItemFragment_Pickup* PickupFragment = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_Pickup>()
		: nullptr;
	if (WorldMeshLoadHandle.IsValid())
	{
		// Cancelling also drops a completion still queued for the previous definition.
		WorldMeshLoadHandle->CancelHandle();
		WorldMeshLoadHandle.Reset();
	}
	const TSoftObjectPtr<UStaticMesh> WorldMesh = PickupFragment ? PickupFragment->WorldMesh : TSoftObjectPtr<UStaticMesh>();
	const UWorld* World = GetWorld();
	if (!WorldMesh.IsNull() && !WorldMesh.Get() && World && World->IsGameWorld())
	{
		// Inventory preloads the Pickup bundle of held items; anything else streams in instead of stalling the frame.
		WorldMeshComponent->SetStaticMesh(nullptr);
		WorldMeshLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			WorldMesh.ToSoftObjectPath(), FStreamableDelegate::CreateUObject(this, &ThisClass::ApplyWorldMesh));
	}
	else
	{
		// Editor preview keeps the synchronous load; game worlds only reach it when the mesh is already resident.
		WorldMesh.LoadSynchronous();
		ApplyWorldMesh();
	}
	WorldMeshComponent->SetRelativeScale3D(PickupFragment ? PickupFragment->WorldScale : FVector::OneVector);

	NiagaraComponent->DeactivateImmediate();
	NiagaraComponent->SetAsset(PickupFragment ? PickupFragment->NiagaraSystem : nullptr);
	if (PickupFragment && PickupFragment->NiagaraSystem)
	{
		NiagaraComponent->Activate(true);
	}
}

void ATerItemPickupActor::ApplyWorldMesh()
{
	WorldMeshLoadHandle.Reset();
	const UTerItemFragment_Pickup* PickupFragment = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_Pickup>()
		: nullptr;
	UStaticMesh* LoadedWorldMesh = PickupFragment ? PickupFragment->WorldMesh.Get() : nullptr;
	WorldMeshComponent->SetStaticMesh(LoadedWorldMesh);
	if (PickupFragment && !PickupFragment->WorldMesh.IsNull() && !LoadedWorldMesh)
	{
		UE_LOG(LogTer, Warning, TEXT("Pickup '%s' failed to load WorldMesh '%s'."),
			*GetPathName(), *PickupFragment->WorldMesh.ToSoftObjectPath().ToString());
	}
}

void ATerItemPickupActor::SyncDefinitionText()
{
	DisplayNameText = ItemDefinition ? ItemDefinition->GetDisplayName() : FText::GetEmpty();
	DescriptionText = ItemDefinition ? ItemDefinition->GetDescription() : FText::GetEmpty();
	if (ScannableComponent)
	{
		ScannableComponent->SetScannableInfo(DisplayNameText, DescriptionText);
	}
}

#undef LOCTEXT_NAMESPACE
