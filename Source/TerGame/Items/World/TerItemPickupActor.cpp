#include "Items/World/TerItemPickupActor.h"

#include "Character/TerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Companion/Scan/TerScannableComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Interaction/Action/TerInteractionAction_Pickup.h"
#include "Items/Fragment/TerItemFragment_Pickup.h"
#include "Items/TerItemDefinition.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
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
	UStaticMesh* LoadedWorldMesh = PickupFragment ? PickupFragment->WorldMesh.LoadSynchronous() : nullptr;
	WorldMeshComponent->SetStaticMesh(LoadedWorldMesh);
	WorldMeshComponent->SetRelativeScale3D(PickupFragment ? PickupFragment->WorldScale : FVector::OneVector);
	if (PickupFragment && !PickupFragment->WorldMesh.IsNull() && !LoadedWorldMesh)
	{
		UE_LOG(LogTer, Warning, TEXT("Pickup '%s' failed to load WorldMesh '%s'."),
			*GetPathName(), *PickupFragment->WorldMesh.ToSoftObjectPath().ToString());
	}

	NiagaraComponent->DeactivateImmediate();
	NiagaraComponent->SetAsset(PickupFragment ? PickupFragment->NiagaraSystem : nullptr);
	if (PickupFragment && PickupFragment->NiagaraSystem)
	{
		NiagaraComponent->Activate(true);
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
