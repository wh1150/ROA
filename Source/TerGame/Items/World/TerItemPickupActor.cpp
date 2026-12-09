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
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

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
	SyncDefinitionText();
	if (bUseInventoryDropPresentation)
	{
		ApplyInventoryDropPresentation();
	}
}

void ATerItemPickupActor::BeginPlay()
{
	if (HasAuthority() && UGameplayMessageSubsystem::HasInstance(this))
	{
		ResetListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerWorldResetMessage>(
			TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
	}

	Super::BeginPlay();
	SyncDefinitionText();

	if (NiagaraComponent && NiagaraComponent->GetAsset())
	{
		NiagaraComponent->Activate(true);
	}
}

void ATerItemPickupActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetListener.Unregister();

	OnPickupCollected.Clear();
	if (WorldMeshLoadHandle)
	{
		WorldMeshLoadHandle->CancelHandle();
		WorldMeshLoadHandle.Reset();
	}

	Super::EndPlay(EndPlayReason);
}

void ATerItemPickupActor::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	if (!IsValid(this) || IsActorBeingDestroyed() || Message.World != GetWorld())
	{
		return;
	}

	Destroy();
}

void ATerItemPickupActor::GetInteractionOptions_Implementation(
	const ATerCharacter* Interactor,
	TArray<FTerInteractionOption>& OutOptions) const
{
	Super::GetInteractionOptions_Implementation(Interactor, OutOptions);
	const FTerItemGrant* SingleItem = Items.Num() == 1 ? &Items[0] : nullptr;

	for (FTerInteractionOption& Option : OutOptions)
	{
		const UTerInteractionAction_Pickup* PickupAction = Cast<UTerInteractionAction_Pickup>(Option.Action);
		if (!PickupAction)
		{
			continue;
		}

		if (Nux > 0 || Items.Num() > 1)
		{
			Option.Prompt = PickupAction->GetVerb();
		}
		else if (SingleItem && SingleItem->Quantity > 1)
		{
			const FText QuantityName = FText::Format(
				LOCTEXT("QuantityNameFormat", "{0} x{1}"),
				DisplayNameText,
				FText::AsNumber(SingleItem->Quantity));
			Option.Prompt = FText::Format(LOCTEXT("PromptFormat", "{0} {1}"), QuantityName, PickupAction->GetVerb());
		}
	}
}

bool ATerItemPickupActor::TryGetInteractionApproachPlan_Implementation(const ATerCharacter* Interactor,
	const FTerInteractionOption& Option, FTerInteractionApproachPlan& OutPlan) const
{
	if (!Super::TryGetInteractionApproachPlan_Implementation(Interactor, Option, OutPlan))
	{
		return false;
	}

	// A Points selection carries the chosen montage, including an intentionally empty one.
	if (OutPlan.Montage || OutPlan.Mode == ETerInteractionApproachMode::Points
		|| !Cast<UTerInteractionAction_Pickup>(Option.Action))
	{
		return true;
	}

	const FTerItemGrant* SingleItem = Items.Num() == 1 ? &Items[0] : nullptr;
	if (SingleItem && IsValid(SingleItem->Definition))
	{
		const UTerItemFragment_Pickup* PickupFragment = SingleItem->Definition->FindFragment<UTerItemFragment_Pickup>();
		if (PickupFragment)
		{
			switch (PickupFragment->MontagePolicy)
			{
			case ETerPickupMontagePolicy::Override:
				OutPlan.Montage = PickupFragment->MontageOverride;
				return true;
			case ETerPickupMontagePolicy::None:
				return true;
			case ETerPickupMontagePolicy::UseCommon:
			default:
				break;
			}
		}
	}

	OutPlan.Montage = Interactor->GetCommonPickupMontage();
	return true;
}

ETerItemGrade ATerItemPickupActor::GetPickupGrade() const
{
	ETerItemGrade HighestGrade = ETerItemGrade::Common;
	for (const FTerItemGrant& Item : Items)
	{
		if (IsValid(Item.Definition))
		{
			HighestGrade = FMath::Max(HighestGrade, Item.Definition->GetGrade());
		}
	}

	return HighestGrade;
}

void ATerItemPickupActor::SetPickupAvailable(const bool bAvailable)
{
	if (!HasAuthority()) return;
	bPickupAvailable = bAvailable;
	SetActorHiddenInGame(!bAvailable);
	SetActorEnableCollision(bAvailable);
	if (!IsValid(this) || IsActorBeingDestroyed())
	{
		return;
	}

	if (NiagaraComponent && NiagaraComponent->GetAsset())
	{
		if (bAvailable) NiagaraComponent->Activate();
		else NiagaraComponent->Deactivate();
	}
}

void ATerItemPickupActor::NotifyCollected(ATerCharacter* Interactor)
{
	if (!IsValid(this) || IsActorBeingDestroyed() || !HasAuthority() || !bPickupAvailable)
	{
		return;
	}

	SetPickupAvailable(false);
	if (!IsValid(this) || IsActorBeingDestroyed())
	{
		return;
	}

	OnPickupCollected.Broadcast(this);
	if (!IsValid(this) || IsActorBeingDestroyed())
	{
		return;
	}

	FGameplayEventData Event;
	Event.Target = this;
	Event.Instigator = Interactor;
	UTerPlayerEventLibrary::SendPlayerGameplayEvent(Interactor, TerPlayerEventTags::Item_PickedUp, Event);
	if (!IsValid(this) || IsActorBeingDestroyed())
	{
		return;
	}

	OnCollected(Interactor);
}

void ATerItemPickupActor::OnCollected_Implementation(ATerCharacter* Interactor)
{
	Destroy();
}

ATerItemPickupActor* ATerItemPickupActor::SpawnPickup(
	UObject* WorldContextObject,
	TSubclassOf<ATerItemPickupActor> PickupActorClass,
	const TArray<FTerItemGrant>& InItems,
	const FTransform& SpawnTransform)
{
	return SpawnPickupInternal(WorldContextObject, PickupActorClass, InItems, 0, SpawnTransform, {});
}

ATerItemPickupActor* ATerItemPickupActor::SpawnPickupInternal(
	UObject* WorldContextObject,
	TSubclassOf<ATerItemPickupActor> PickupActorClass,
	const TArray<FTerItemGrant>& InItems,
	const int32 InNux,
	const FTransform& SpawnTransform,
	TFunction<void(ATerItemPickupActor&)> InitializePickup)
{
	if (!GEngine || (InItems.IsEmpty() && InNux <= 0))
	{
		return nullptr;
	}

	if (InItems.ContainsByPredicate([](const FTerItemGrant& Item)
	{
		return !IsValid(Item.Definition) || Item.Quantity <= 0;
	}))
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

	PickupActor->Items = InItems;
	PickupActor->Nux = InNux;
	PickupActor->bSpawning = true;
	if (InitializePickup)
	{
		InitializePickup(*PickupActor);
	}

	AActor* FinishedActor = UGameplayStatics::FinishSpawningActor(PickupActor, SpawnTransform);
	if (!IsValid(FinishedActor))
	{
		return nullptr;
	}
	PickupActor->SetLifeSpan(0.0f);
	PickupActor->bSpawning = false;
	return PickupActor;
}

void ATerItemPickupActor::ApplyInventoryDropPresentation()
{
	const UTerItemDefinition* Definition = Items.Num() == 1 ? Items[0].Definition.Get() : nullptr;
	const UTerItemFragment_Pickup* PickupFragment = Definition
		? Definition->FindFragment<UTerItemFragment_Pickup>()
		: nullptr;
	if (WorldMeshLoadHandle.IsValid())
	{
		// Cancelling also drops a completion still queued for the previous definition.
		WorldMeshLoadHandle->CancelHandle();
		WorldMeshLoadHandle.Reset();
	}
	const TSoftObjectPtr<UStaticMesh> WorldMesh = PickupFragment ? PickupFragment->WorldMesh : TSoftObjectPtr<UStaticMesh>();
	if (!WorldMesh.IsNull() && !WorldMesh.Get())
	{
		// Inventory preloads the Pickup bundle of held items; anything else streams in instead of stalling the frame.
		WorldMeshComponent->SetStaticMesh(nullptr);
		WorldMeshLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			WorldMesh.ToSoftObjectPath(), FStreamableDelegate::CreateUObject(this, &ThisClass::ApplyWorldMesh));
	}
	else
	{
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
	const UTerItemDefinition* Definition = Items.Num() == 1 ? Items[0].Definition.Get() : nullptr;
	const UTerItemFragment_Pickup* PickupFragment = Definition
		? Definition->FindFragment<UTerItemFragment_Pickup>()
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
	if (Items.IsEmpty() && Nux > 0)
	{
		if (ScannableComponent)
		{
			const FText ScanName = FText::Format(
				LOCTEXT("NuxScanNameFormat", "NUX ×{0}"),
				FText::AsNumber(Nux));
			ScannableComponent->SetScannableInfo(ScanName, DescriptionText);
		}

		return;
	}

	if (Items.Num() != 1 || !IsValid(Items[0].Definition))
	{
		return;
	}

	DisplayNameText = Items[0].Definition->GetDisplayName();
	DescriptionText = Items[0].Definition->GetDescription();
	if (ScannableComponent)
	{
		ScannableComponent->SetScannableInfo(DisplayNameText, DescriptionText);
	}
}

#undef LOCTEXT_NAMESPACE
