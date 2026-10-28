#include "Player/Abilities/TerGameplayAbility_UseItem.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "ActiveGameplayEffectHandle.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "GameplayEffect.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Items/Fragment/TerItemFragment_Usable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemTags.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
#include "TimerManager.h"

UTerGameplayAbility_UseItem::UTerGameplayAbility_UseItem()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	SetAssetTags(FGameplayTagContainer(TerPlayerTags::State_Action_UseItem));
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_UseItem);

	FAbilityTriggerData TriggerData;
	TriggerData.TriggerTag = TerItemTags::Action_Use;
	TriggerData.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
	AbilityTriggers.Add(TriggerData);

	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_UseItem);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Rest);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Attack);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_ChargeInput);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Charge);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Guard);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Interact);
}

bool UTerGameplayAbility_UseItem::CanHandleItem(const UTerItemInstance& ItemInstance) const
{
	const UTerItemDefinition* Definition = ItemInstance.GetDefinition();
	return Definition && Definition->FindFragment<UTerItemFragment_Usable>();
}

bool UTerGameplayAbility_UseItem::ResolveItemUse(const UTerItemInstance& ItemInstance,
	TArray<FTerResolvedConsumableEffect>& OutEffects, UAnimMontage*& OutMontage, FString& OutError) const
{
	const UTerItemDefinition* Definition = ItemInstance.GetDefinition();
	const UTerItemFragment_Usable* Usable = Definition ? Definition->FindFragment<UTerItemFragment_Usable>() : nullptr;
	OutMontage = Usable ? Usable->UseMontage.Get() : nullptr;
	OutEffects.Reset();
	if (!Definition)
	{
		OutError = TEXT("The requested item has no Definition.");
		return false;
	}
	if (!CanHandleItem(ItemInstance) || !Usable)
	{
		OutError = TEXT("The requested item has no supported usable Fragment.");
		return false;
	}
	return Usable->ResolveUse(ItemInstance, OutEffects, OutError);
}

bool UTerGameplayAbility_UseItem::PayItemUseCost(UTerInventoryManagerComponent& Inventory, UTerItemInstance& ItemInstance) const
{
	const UTerItemDefinition* Definition = ItemInstance.GetDefinition();
	const UTerItemFragment_Usable* Usable = Definition ? Definition->FindFragment<UTerItemFragment_Usable>() : nullptr;
	return Usable && Usable->PayUseCost(Inventory, ItemInstance);
}

bool UTerGameplayAbility_UseItem::ShouldAbilityRespondToEvent(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayEventData* Payload) const
{
	ActivationCheckItem.Reset();
	const UTerItemInstance* ItemInstance = Payload ? Cast<UTerItemInstance>(Payload->OptionalObject) : nullptr;
	if (!IsValid(ItemInstance) || !CanHandleItem(*ItemInstance) || !Super::ShouldAbilityRespondToEvent(ActorInfo, Payload))
	{
		return false;
	}
	ActivationCheckItem = ItemInstance;
	return true;
}

bool UTerGameplayAbility_UseItem::CanActivateAbilityForItem(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const UTerItemInstance* ItemInstance, FGameplayTagContainer* OptionalRelevantTags) const
{
	ActivationCheckItem = ItemInstance;
	const bool bCanActivate = CanActivateAbility(Handle, ActorInfo, nullptr, nullptr, OptionalRelevantTags);
	ActivationCheckItem.Reset();
	return bCanActivate;
}

bool UTerGameplayAbility_UseItem::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	const UTerItemInstance* ItemInstance = ActivationCheckItem.Get();
	ActivationCheckItem.Reset();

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
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(ActorInfo ? ActorInfo->OwnerActor.Get() : nullptr);
	const UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	TArray<FTerResolvedConsumableEffect> Effects;
	UAnimMontage* Montage = nullptr;
	FString Error;
	if (!Inventory)
	{
		Error = TEXT("Inventory is unavailable.");
	}
	else if (!IsValid(ItemInstance))
	{
		Error = TEXT("The target item is unavailable; item-aware queries must supply an ItemInstance.");
	}
	else if (!Inventory->ContainsItem(ItemInstance))
	{
		Error = TEXT("The requested item is not owned by this inventory.");
	}
	else if (!CanHandleItem(*ItemInstance))
	{
		Error = TEXT("This use ability does not support the requested item.");
	}
	else if (ResolveItemUse(*ItemInstance, Effects, Montage, Error))
	{
		return true;
	}
	if (bShouldLogFailure)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: UseItem activation rejected the item: %s"),
			Error.IsEmpty() ? TEXT("Effect resolution failed without a reason.") : *Error);
	}
	return false;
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
	TArray<FTerResolvedConsumableEffect> ResolvedEffects;
	UAnimMontage* UseMontage = nullptr;
	FString ResolveError;
	if (!Definition || !CanHandleItem(*ItemInstance))
	{
		FailActivation(TEXT("the requested item has no Definition or is unsupported by this use ability."));
		return;
	}
	if (!ResolveItemUse(*ItemInstance, ResolvedEffects, UseMontage, ResolveError))
	{
		FailActivation(ResolveError.IsEmpty() ? TEXT("effect resolution failed without a reason.") : *ResolveError);
		return;
	}

	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		FailActivation(TEXT("CommitAbility was rejected."));
		return;
	}

	// Consume the current sprint request; holding its key must not resume it after item use.
	Character->GetTerCharacterMovement()->SetSprintRequested(false);
	ActiveItemInstance = ItemInstance;
	bApplyEventReceived = false;
	bApplied = false;

	if (!UseMontage)
	{
		bApplyEventReceived = true;
		ApplyConsumable();
		EndAbility(Handle, ActorInfo, ActivationInfo, true, !bApplied);
		return;
	}
	const float MontagePlayRate = 1.0f;
	if (!StartUseSafetyTimer(*UseMontage, MontagePlayRate))
	{
		FailActivation(TEXT("could not start the montage safety timer: world, montage duration, play rate or grace time is invalid."));
		return;
	}
	MovementModeSource = Character;
	Character->MovementModeChangedDelegate.AddDynamic(this, &ThisClass::HandleMovementModeChanged);

	UAbilityTask_WaitGameplayEvent* EventTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, TerItemTags::Event_Apply, nullptr, true, true);
	EventTask->EventReceived.AddDynamic(this, &ThisClass::HandleApplyEvent);
	EventTask->ReadyForActivation();

	UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, UseMontage, MontagePlayRate, NAME_None, true);
	MontageTask->OnCompleted.AddDynamic(this, &ThisClass::HandleMontageCompleted);
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	MontageTask->ReadyForActivation();
}

bool UTerGameplayAbility_UseItem::StartUseSafetyTimer(const UAnimMontage& Montage, float PlayRate)
{
	UWorld* World = GetWorld();
	// PlayMontageAndWait applies the same non-shipping GAS scaler to its input rate.
	UAbilitySystemGlobals::NonShipping_ApplyGlobalAbilityScaler_Rate(PlayRate);
	const float EffectiveRate = FMath::Abs(PlayRate * Montage.RateScale);
	if (!World || !FMath::IsFinite(EffectiveRate) || EffectiveRate <= UE_SMALL_NUMBER ||
		!FMath::IsFinite(MontageSafetyGraceTime) || MontageSafetyGraceTime < 0.0f)
	{
		return false;
	}
	const float Timeout = Montage.GetPlayLength() / EffectiveRate + MontageSafetyGraceTime;
	if (!FMath::IsFinite(Timeout) || Timeout <= 0.0f)
	{
		return false;
	}
	World->GetTimerManager().SetTimer(UseSafetyTimer, this, &ThisClass::HandleUseSafetyTimeout, Timeout, false);
	return true;
}

void UTerGameplayAbility_UseItem::HandleUseSafetyTimeout()
{
	if (IsActive())
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: UseItem montage safety timer expired for '%s' (ApplyEventReceived=%s, EffectsApplied=%s); cancelling ability."),
			*GetNameSafe(ActiveItemInstance), bApplyEventReceived ? TEXT("true") : TEXT("false"), bApplied ? TEXT("true") : TEXT("false"));
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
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
	TArray<FTerResolvedConsumableEffect> ResolvedEffects;
	FString ResolveError;
	UAnimMontage* UseMontage = nullptr;
	if (!CanHandleItem(*ActiveItemInstance))
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: this use ability no longer supports the active item."));
		return false;
	}
	if (!ResolveItemUse(*ActiveItemInstance, ResolvedEffects, UseMontage, ResolveError))
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.Item: Consumable apply failed: %s Item was not consumed."),
			ResolveError.IsEmpty() ? TEXT("Effect resolution failed without a reason.") : *ResolveError);
		return false;
	}
	TArray<FGameplayEffectSpecHandle> EffectSpecs;
	EffectSpecs.Reserve(ResolvedEffects.Num());
	for (int32 EffectIndex = 0; EffectIndex < ResolvedEffects.Num(); ++EffectIndex)
	{
		const FTerResolvedConsumableEffect& EffectEntry = ResolvedEffects[EffectIndex];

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
		EffectSpec.Data->SetSetByCallerMagnitude(EffectEntry.SetByCallerTag, EffectEntry.Magnitude);
	}

	if (!PayItemUseCost(*Inventory, *ActiveItemInstance))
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
				EffectIndex, *GetNameSafe(ResolvedEffects[EffectIndex].EffectClass.Get()));
			bAllEffectsApplied = false;
		}
	}
	bApplied = bAllEffectsApplied;
	if (bAllEffectsApplied)
	{
		FGameplayEventData Event;
		Event.Instigator = GetAvatarActorFromActorInfo();
		Event.Target = Event.Instigator;
		Event.OptionalObject = ActiveItemInstance;
		UTerPlayerEventLibrary::SendPlayerGameplayEvent(GetOwningActorFromActorInfo(), TerPlayerEventTags::Item_Used, Event);
	}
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

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UseSafetyTimer);
	}
	UseSafetyTimer.Invalidate();
	UnbindMovementModeChanged();
	ActiveItemInstance = nullptr;
	bApplyEventReceived = false;
	bApplied = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
