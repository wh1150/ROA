#include "Player/Abilities/TerGameplayAbility_UseItem.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "ActiveGameplayEffectHandle.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Items/Fragment/TerItemFragment_Consumable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"

UTerGameplayAbility_UseItem::UTerGameplayAbility_UseItem()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	SetAssetTags(FGameplayTagContainer(TerPlayerTags::State_Action_UseItem));
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_UseItem);

	FAbilityTriggerData TriggerData;
	TriggerData.TriggerTag = TerItemTags::Event_Use;
	TriggerData.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
	AbilityTriggers.Add(TriggerData);

	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Attack);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_ChargeInput);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Charge);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Guard);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Interact);
}

bool UTerGameplayAbility_UseItem::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const ACharacter* Character = Cast<ACharacter>(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr);
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	// UE 5.8 does not export FScopedCanActivateAbilityLogEnabler's counter from the GameplayAbilities DLL.
	// This event-triggered ability receives source/target tags on real activation attempts, unlike debug queries.
	const bool bShouldLogFailure = SourceTags || TargetTags;
	if (!Movement)
	{
		if (bShouldLogFailure)
		{
			UE_LOG(LogTer, Warning, TEXT("Ter.Item: UseItem activation failed: character movement component is unavailable."));
		}
		return false;
	}
	if (!Movement->IsMovingOnGround())
	{
		if (bShouldLogFailure)
		{
			UE_LOG(LogTer, Warning, TEXT("Ter.Item: UseItem activation failed: player is not on the ground."));
		}
		return false;
	}
	return true;
}

void UTerGameplayAbility_UseItem::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	ATerCharacter* Character = Cast<ATerCharacter>(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr);
	ATerPlayerState* PlayerState = Cast<ATerPlayerState>(ActorInfo ? ActorInfo->OwnerActor.Get() : nullptr);
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	const UTerItemInstance* RequestedItemInstance = TriggerEventData ? Cast<UTerItemInstance>(TriggerEventData->OptionalObject) : nullptr;
	UTerItemInstance* ItemInstance = Inventory && RequestedItemInstance
		? Inventory->FindItemByInstanceId(RequestedItemInstance->GetInstanceId()) : nullptr;
	const UTerItemDefinition* Definition = ItemInstance ? ItemInstance->GetDefinition() : nullptr;
	const UTerItemFragment_Consumable* Consumable = Definition ? Definition->FindFragment<UTerItemFragment_Consumable>() : nullptr;
	auto FailActivation = [&](const TCHAR* Reason)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: UseItem activation failed: %s"), Reason);
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
	};
	if (!Character)
	{
		FailActivation(TEXT("player character is unavailable."));
		return;
	}
	if (!Inventory || !RequestedItemInstance)
	{
		FailActivation(TEXT("inventory or event OptionalObject is unavailable."));
		return;
	}
	if (!ItemInstance || ItemInstance != RequestedItemInstance)
	{
		FailActivation(TEXT("the requested item instance is not owned by this inventory."));
		return;
	}
	if (!Definition || !Consumable)
	{
		FailActivation(TEXT("the requested item has no consumable fragment."));
		return;
	}
	if (Consumable->ConsumeCount < 1 || ItemInstance->GetStackCount() < Consumable->ConsumeCount)
	{
		FailActivation(TEXT("the requested item stack cannot pay the configured consume count."));
		return;
	}
	if (Consumable->Effects.IsEmpty())
	{
		FailActivation(TEXT("the consumable has no gameplay effects."));
		return;
	}
	for (const FTerConsumableEffectEntry& EffectEntry : Consumable->Effects)
	{
		if (!EffectEntry.EffectClass)
		{
			FailActivation(TEXT("the consumable contains an empty gameplay effect class."));
			return;
		}
	}
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		FailActivation(TEXT("CommitAbility was rejected."));
		return;
	}

	ActiveItemInstance = ItemInstance;
	bApplyEventReceived = false;
	bApplied = false;

	if (!Consumable->UseMontage)
	{
		bApplyEventReceived = true;
		ApplyConsumable();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, !bApplied);
		return;
	}
	MovementModeSource = Character;
	Character->MovementModeChangedDelegate.AddDynamic(this, &ThisClass::HandleMovementModeChanged);

	UAbilityTask_WaitGameplayEvent* EventTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, TerItemTags::Event_Apply, nullptr, true, true);
	EventTask->EventReceived.AddDynamic(this, &ThisClass::HandleApplyEvent);
	EventTask->ReadyForActivation();

	UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Consumable->UseMontage, 1.0f, NAME_None, true);
	MontageTask->OnCompleted.AddDynamic(this, &ThisClass::HandleMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	MontageTask->ReadyForActivation();
}

bool UTerGameplayAbility_UseItem::ApplyConsumable()
{
	if (bApplied || !ActiveItemInstance)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: no active item or the item was already applied."));
		return false;
	}

	ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwningActorFromActorInfo());
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponentFromActorInfo();
	const UTerItemDefinition* Definition = ActiveItemInstance->GetDefinition();
	const UTerItemFragment_Consumable* Consumable = Definition ? Definition->FindFragment<UTerItemFragment_Consumable>() : nullptr;
	if (!Inventory || !AbilitySystem)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: inventory or AbilitySystem is unavailable."));
		return false;
	}
	if (!Inventory->ContainsItem(ActiveItemInstance))
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: active item is no longer in the inventory."));
		return false;
	}
	if (!Consumable || Consumable->Effects.IsEmpty())
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: fragment or gameplay effect list is unavailable."));
		return false;
	}
	if (Consumable->ConsumeCount < 1 || ActiveItemInstance->GetStackCount() < Consumable->ConsumeCount)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: active stack cannot pay the consume count."));
		return false;
	}

	TArray<FGameplayEffectSpecHandle> EffectSpecs;
	EffectSpecs.Reserve(Consumable->Effects.Num());
	for (int32 EffectIndex = 0; EffectIndex < Consumable->Effects.Num(); ++EffectIndex)
	{
		const FTerConsumableEffectEntry& EffectEntry = Consumable->Effects[EffectIndex];
		if (!EffectEntry.EffectClass)
		{
			UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: effect %d has no class."), EffectIndex);
			return false;
		}

		const UGameplayEffect* Effect = EffectEntry.EffectClass->GetDefaultObject<UGameplayEffect>();
		FGameplayTagContainer RequiredTags;
		bool bUsesNameBasedSetByCaller = false;
		FTerConsumableEffectEntry::GatherRequiredSetByCallerTags(*Effect, RequiredTags, bUsesNameBasedSetByCaller);
		if (bUsesNameBasedSetByCaller)
		{
			UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: effect %d (%s) requires a name-based SetByCaller magnitude; item was not consumed."),
				EffectIndex, *GetNameSafe(EffectEntry.EffectClass.Get()));
			return false;
		}
		for (const FGameplayTag& RequiredTag : RequiredTags)
		{
			if (!EffectEntry.SetByCallerMagnitudes.Contains(RequiredTag))
			{
				UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: effect %d (%s) is missing required SetByCaller tag %s; item was not consumed."),
					EffectIndex, *GetNameSafe(EffectEntry.EffectClass.Get()), *RequiredTag.ToString());
				return false;
			}
		}

		FGameplayEffectSpecHandle& EffectSpec = EffectSpecs.Add_GetRef(
			MakeOutgoingGameplayEffectSpec(EffectEntry.EffectClass, GetAbilityLevel()));
		if (!EffectSpec.IsValid())
		{
			UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: could not create spec for effect %d (%s)."),
				EffectIndex, *GetNameSafe(EffectEntry.EffectClass.Get()));
			return false;
		}
		FGameplayEffectContextHandle EffectContext = EffectSpec.Data->GetContext();
		EffectContext.AddSourceObject(Definition);
		for (const TPair<FGameplayTag, float>& Pair : EffectEntry.SetByCallerMagnitudes)
		{
			if (!Pair.Key.IsValid() || !FMath::IsFinite(Pair.Value))
			{
				UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: effect %d has invalid SetByCaller data."), EffectIndex);
				return false;
			}
			EffectSpec.Data->SetSetByCallerMagnitude(Pair.Key, Pair.Value);
		}
	}

	if (Inventory->ConsumeItem(ActiveItemInstance, Consumable->ConsumeCount) != Consumable->ConsumeCount)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: inventory rejected consumption."));
		return false;
	}

	bool bAllEffectsApplied = true;
	for (int32 EffectIndex = 0; EffectIndex < EffectSpecs.Num(); ++EffectIndex)
	{
		const FActiveGameplayEffectHandle AppliedHandle = AbilitySystem->ApplyGameplayEffectSpecToSelf(*EffectSpecs[EffectIndex].Data.Get());
		if (!AppliedHandle.WasSuccessfullyApplied())
		{
			UE_LOG(LogTer, Error, TEXT("Ter.Item: Consumable effect %d (%s) was not successfully applied after consumption."),
				EffectIndex, *GetNameSafe(Consumable->Effects[EffectIndex].EffectClass.Get()));
			bAllEffectsApplied = false;
		}
	}
	bApplied = bAllEffectsApplied;
	return bAllEffectsApplied;
}

void UTerGameplayAbility_UseItem::HandleApplyEvent(FGameplayEventData Payload)
{
	if (IsActive())
	{
		bApplyEventReceived = true;
		ApplyConsumable();
	}
}

void UTerGameplayAbility_UseItem::HandleMontageCompleted()
{
	if (!bApplyEventReceived)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: Use montage completed without receiving apply event '%s'."),
			*TerItemTags::Event_Apply.GetTag().ToString());
	}
	else if (!bApplied)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: Use montage received apply event '%s', but applying the consumable failed."),
			*TerItemTags::Event_Apply.GetTag().ToString());
	}
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, !bApplied);
	}
}

void UTerGameplayAbility_UseItem::HandleMontageInterrupted()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UTerGameplayAbility_UseItem::HandleMovementModeChanged(
	ACharacter* Character,
	const EMovementMode PreviousMovementMode,
	const uint8 PreviousCustomMode)
{
	if (!IsActive() || bApplied || Character != MovementModeSource.Get())
	{
		return;
	}
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement || !Movement->IsMovingOnGround())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UTerGameplayAbility_UseItem::UnbindMovementModeChanged()
{
	if (ACharacter* Character = MovementModeSource.Get())
	{
		Character->MovementModeChangedDelegate.RemoveDynamic(this, &ThisClass::HandleMovementModeChanged);
	}
	MovementModeSource.Reset();
}

void UTerGameplayAbility_UseItem::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const bool bReplicateEndAbility,
	const bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}
	if (ScopeLockCount > 0)
	{
		WaitingToExecute.Add(FPostLockDelegate::CreateUObject(this, &ThisClass::EndAbility,
			Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled));
		return;
	}

	UnbindMovementModeChanged();
	ActiveItemInstance = nullptr;
	bApplyEventReceived = false;
	bApplied = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
