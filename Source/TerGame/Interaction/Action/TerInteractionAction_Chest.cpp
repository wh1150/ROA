#include "Interaction/Action/TerInteractionAction_Chest.h"

#include "Character/TerCharacter.h"
#include "Interaction/TerChestPresenter.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemRowData.h"
#include "Items/World/TerItemPickupActor.h"
#include "Suget/Scan/TerScannableComponent.h"
#include "TerLogChannels.h"
#include "World/Progress/TerWorldProgressComponent.h"
#include "World/Progress/TerWorldProgressTags.h"
#include "World/Reset/TerWorldResetTags.h"
#include "World/Reset/TerWorldResetTypes.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInteractionAction_Chest)

#define LOCTEXT_NAMESPACE "TerInteractionAction_Chest"

namespace TerInteractionAction_ChestPrivate
{
	void SetChestScanEnabled(AActor* Target, bool bEnabled)
	{
		if (!Target)
		{
			return;
		}

		if (UTerScannableComponent* Scannable = Target->FindComponentByClass<UTerScannableComponent>())
		{
			Scannable->SetScanEnabled(bEnabled);
		}
	}
}

UTerInteractionAction_Chest::UTerInteractionAction_Chest()
{
	Verb = LOCTEXT("OpenVerb", "열기");
}

void UTerInteractionAction_Chest::OnTargetBeginPlay(AActor* Target)
{
	if (!Target->HasAuthority())
	{
		return;
	}

	TargetActor = Target;
	const TInlineComponentArray<UTerWorldProgressComponent*> Components(Target);
	for (UTerWorldProgressComponent* Component : Components)
	{
		if (Component->GetProgressKey().Kind == TerWorldProgressTags::Kind_Chest)
		{
			ProgressComponent = Component;
			Component->OnProgressResolved.AddUniqueDynamic(this, &ThisClass::HandleProgressResolved);
			break;
		}
	}

	if (UGameplayMessageSubsystem::HasInstance(Target))
	{
		ResetListener = UGameplayMessageSubsystem::Get(Target).RegisterListener<FTerWorldResetMessage>(
			TerWorldResetTags::Message_Reset, this, &ThisClass::HandleWorldReset);
	}

	if (!ProgressComponent.IsValid() && bOpened)
	{
		ApplyProgressState(false);
	}
}

void UTerInteractionAction_Chest::OnTargetEndPlay()
{
	++StateRevision;
	TargetActor.Reset();
	ResetListener.Unregister();
	if (UTerWorldProgressComponent* Component = ProgressComponent.Get())
	{
		Component->OnProgressResolved.RemoveDynamic(this, &ThisClass::HandleProgressResolved);
	}
	ProgressComponent.Reset();

	bProgressResolved = false;
	bCollected = false;
	// A streamed actor can keep its Blueprint presentation across EndPlay and BeginPlay.
	DestroyPendingPickup();
}

bool UTerInteractionAction_Chest::CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const
{
	const UTerWorldProgressComponent* Component = ProgressComponent.Get();
	return !bOpened && !bOpening && IsValid(Interactor) && IsValid(Target) && TargetActor.Get() == Target
		&& (!Items.IsEmpty() || Nux > 0)
		&& (!Component || (bProgressResolved && Component->IsProgressReady()));
}

bool UTerInteractionAction_Chest::Execute_Implementation(ATerCharacter* Interactor, AActor* Target)
{
	if (!CanExecute_Implementation(Interactor, Target) || !CanExecute(Interactor, Target))
	{
		return false;
	}

	if (!ensureMsgf(Interactor->HasAuthority() && Target->HasAuthority(), TEXT("Chest interaction must execute on authority.")))
	{
		return false;
	}

	TGuardValue<bool> OpeningGuard(bOpening, true);
	const uint32 OpeningRevision = StateRevision;
	const bool bHasPresenter = Target->GetClass()->ImplementsInterface(UTerChestPresenter::StaticClass());
	FTransform SpawnTransform(Target->GetActorRotation(), Target->GetActorLocation());
	if (bHasPresenter)
	{
		SpawnTransform = ITerChestPresenter::Execute_GetChestItemSpawnTransform(Target);
	}
	if (StateRevision != OpeningRevision || !TargetActor.IsValid())
	{
		return false;
	}

	ATerItemPickupActor* Pickup = ATerItemPickupActor::SpawnPickupInternal(
		Target,
		PickupClass,
		Items,
		Nux,
		SpawnTransform,
		[this](ATerItemPickupActor& SpawnedPickup)
		{
			PendingPickup = &SpawnedPickup;
			PickupCollectedHandle = SpawnedPickup.OnPickupCollected.AddUObject(this, &ThisClass::HandlePickupCollected);
			SpawnedPickup.OnDestroyed.AddUniqueDynamic(this, &ThisClass::HandlePickupDestroyed);
		});

	if (!IsValid(Pickup) || StateRevision != OpeningRevision || !TargetActor.IsValid())
	{
		DestroyPendingPickup();
		return false;
	}

	bOpened = true;
	if (bHasPresenter)
	{
		ITerChestPresenter::Execute_OnChestOpened(Target, false);
	}
	return true;
}

void UTerInteractionAction_Chest::HandlePickupCollected(ATerItemPickupActor* Pickup)
{
	if (PendingPickup.Get() != Pickup || !bOpened || bCollected)
	{
		return;
	}

	Pickup->OnPickupCollected.Remove(PickupCollectedHandle);
	Pickup->OnDestroyed.RemoveDynamic(this, &ThisClass::HandlePickupDestroyed);
	PickupCollectedHandle.Reset();
	PendingPickup.Reset();

	bCollected = true;
	TerInteractionAction_ChestPrivate::SetChestScanEnabled(TargetActor.Get(), false);

	if (UTerWorldProgressComponent* Component = ProgressComponent.Get())
	{
		if (Component->IsPersistentParticipant())
		{
			Component->RecordCompleted();
		}
	}
}

void UTerInteractionAction_Chest::HandlePickupDestroyed(AActor* Actor)
{
	ATerItemPickupActor* Pickup = PendingPickup.Get();
	if (!Pickup || Pickup != Actor || !bOpened || bCollected)
	{
		return;
	}

	// The acquired message can destroy the pickup after inventory commit, before NotifyCollected.
	if (Pickup->bGrantCommitted)
	{
		HandlePickupCollected(Pickup);
		return;
	}

	ApplyProgressState(false);
}

void UTerInteractionAction_Chest::HandleProgressResolved(bool bCompleted)
{
	if (TargetActor.IsValid())
	{
		bProgressResolved = true;
		ApplyProgressState(bCompleted);
	}
}

void UTerInteractionAction_Chest::HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message)
{
	const AActor* Target = TargetActor.Get();
	if (!Target || Message.World != Target->GetWorld())
	{
		return;
	}

	if (Message.Reason == ETerWorldResetReason::Rest && !bCollected)
	{
		const ATerItemPickupActor* Pickup = PendingPickup.Get();
		if (!Pickup || !Pickup->bGrantCommitted)
		{
			ApplyProgressState(false);
		}
	}
	else if (Message.Reason == ETerWorldResetReason::Load)
	{
		const UTerWorldProgressComponent* Component = ProgressComponent.Get();
		if (Component && Component->IsProgressReady())
		{
			HandleProgressResolved(Component->IsCompleted());
		}
	}
}

void UTerInteractionAction_Chest::ApplyProgressState(bool bCompleted)
{
	const bool bNotifyPresenter = bOpened != bCompleted || (bCompleted && !bCollected);
	const uint32 AppliedRevision = ++StateRevision;
	bOpened = bCompleted;
	bCollected = bCompleted;
	TerInteractionAction_ChestPrivate::SetChestScanEnabled(TargetActor.Get(), !bCompleted);
	DestroyPendingPickup();

	AActor* Target = TargetActor.Get();
	if (!bNotifyPresenter || StateRevision != AppliedRevision || !Target
		|| !Target->GetClass()->ImplementsInterface(UTerChestPresenter::StaticClass()))
	{
		return;
	}

	if (bCompleted)
	{
		ITerChestPresenter::Execute_OnChestOpened(Target, true);
	}
	else
	{
		ITerChestPresenter::Execute_OnChestClosed(Target);
	}
}

void UTerInteractionAction_Chest::DestroyPendingPickup()
{
	ATerItemPickupActor* Pickup = PendingPickup.Get();
	PendingPickup.Reset();
	const FDelegateHandle Handle = PickupCollectedHandle;
	PickupCollectedHandle.Reset();

	if (Pickup)
	{
		Pickup->OnPickupCollected.Remove(Handle);
		Pickup->OnDestroyed.RemoveDynamic(this, &ThisClass::HandlePickupDestroyed);
		if (!Pickup->IsActorBeingDestroyed())
		{
			Pickup->Destroy();
		}
	}
}

#if WITH_EDITOR
EDataValidationResult UTerInteractionAction_Chest::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = CombineDataValidationResults(Super::IsDataValid(Context), EDataValidationResult::Valid);

	const AActor* Target = GetTypedOuter<AActor>();
	if (Target && !Target->GetClass()->ImplementsInterface(UTerChestPresenter::StaticClass()))
	{
		Context.AddWarning(LOCTEXT("MissingChestPresenter",
			"The chest actor has no TerChestPresenter. The pickup will spawn at the actor location."));
	}

	for (int32 ItemIndex = 0; ItemIndex < Items.Num(); ++ItemIndex)
	{
		const FTerItemGrant& Item = Items[ItemIndex];
		if (!IsValid(Item.Definition))
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidDefinition", "Chest item {0} must have a valid Definition."),
				FText::AsNumber(ItemIndex)));
			Result = EDataValidationResult::Invalid;
			continue;
		}

		if (Item.Quantity <= 0)
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidQuantity", "Chest item {0} Quantity must be greater than 0."),
				FText::AsNumber(ItemIndex)));
			Result = EDataValidationResult::Invalid;
		}

		const FTerItemCommonRow* CommonData = Item.Definition->GetCommonData();
		if (!CommonData || CommonData->MaxStackCount <= 0)
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidMaxStackCount", "Chest item {0} Definition must resolve to a MaxStackCount greater than 0."),
				FText::AsNumber(ItemIndex)));
			Result = EDataValidationResult::Invalid;
		}
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
