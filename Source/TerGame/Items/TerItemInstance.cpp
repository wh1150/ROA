
#include "Items/TerItemInstance.h"

#include "Items/TerItemDefinition.h"
#include "Items/TerItemFragment.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "Items/TerItemActionDispatcher.h"
#include "Items/TerItemTags.h"
#include "Player/Abilities/TerGameplayAbility_UseItem.h"
#include "UObject/UnrealType.h"

namespace TerItemInstancePrivate
{
	bool HasEventTrigger(const UGameplayAbility& Ability, FGameplayTag ActionTag)
	{
		// AbilityTriggers is protected engine data, with no public accessor. Read its reflected
		// array on the spec's CDO so native and BP overrides are treated identically.
		static const FArrayProperty* Property = FindFProperty<FArrayProperty>(UGameplayAbility::StaticClass(), TEXT("AbilityTriggers"));
		check(Property);
		const auto* Triggers = Property->ContainerPtrToValuePtr<TArray<FAbilityTriggerData>>(&Ability);
		return Triggers->ContainsByPredicate([ActionTag](const FAbilityTriggerData& Trigger)
		{
			// HandleGameplayEvent walks the event tag's parents as well as the exact tag.
			return Trigger.TriggerSource == EGameplayAbilityTriggerSource::GameplayEvent && ActionTag.MatchesTag(Trigger.TriggerTag);
		});
	}
}

TArray<FTerItemAction> UTerItemInstance::GetActions(UAbilitySystemComponent* AbilitySystem, const FTerItemActionContext& Context) const
{
	TArray<FTerItemAction> Result;
	if (!Definition)
	{
		return Result;
	}
	FGameplayTagContainer Actions;
	for (const UTerItemFragment* Fragment : Definition->Fragments)
	{
		if (Fragment)
		{
			Fragment->GetProvidedActions(Actions);
		}
	}
	// Selling is a common-row capability rather than an item-kind Fragment capability.
	if (Context.bIsShop && Definition->IsSellable())
	{
		Actions.AddTag(TerItemTags::Action_UI_Sell);
	}
	for (FGameplayTag Tag : Actions)
	{
		bool bEnabled = true;
		if (Tag.MatchesTag(TerItemTags::Action_UI))
		{
			if ((Tag == TerItemTags::Action_UI_Drop && (Definition->IsRemovalBlocked() || !RuntimeState.IsEmpty())) ||
				(Tag == TerItemTags::Action_UI_Sell && (!Context.bIsShop || !Definition->IsSellable())) ||
				Tag == TerItemTags::Action_UI_Equip || Tag == TerItemTags::Action_UI_Unequip)
			{
				continue;
			}
		}
		else
		{
			if (!AbilitySystem || !AbilitySystem->AbilityActorInfo.IsValid())
			{
				UE_LOG(LogTer, Warning, TEXT("Cannot query item '%s' action '%s': %s."), *GetNameSafe(Definition), *Tag.ToString(),
					!AbilitySystem ? TEXT("ASC is null") : TEXT("ASC ActorInfo is invalid"));
				continue;
			}
			int32 TriggerCount = 0;
			int32 ResponseCount = 0;
			bEnabled = false;
			if (AbilitySystem && AbilitySystem->AbilityActorInfo.IsValid())
			{
				FScopedAbilityListLock AbilityLock(*AbilitySystem);
				FGameplayEventData Payload;
				Payload.EventTag = Tag;
				Payload.OptionalObject = this;
				Payload.Instigator = AbilitySystem->GetAvatarActor();
				Payload.Target = AbilitySystem->GetOwnerActor();
				for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
				{
					if (!Spec.Ability || !TerItemInstancePrivate::HasEventTrigger(*Spec.Ability, Tag))
					{
						continue;
					}
					++TriggerCount;
					const UGameplayAbility* Ability = Spec.GetPrimaryInstance();
					if (!Ability)
					{
						Ability = Spec.Ability;
					}
					const FGameplayAbilityActorInfo* ActorInfo = AbilitySystem->AbilityActorInfo.Get();
					if (!Ability->ShouldAbilityRespondToEvent(ActorInfo, &Payload))
					{
						continue;
					}
					++ResponseCount;
					const UTerGameplayAbility_UseItem* UseAbility = Cast<UTerGameplayAbility_UseItem>(Ability);
					const bool bCanActivate = UseAbility
						? UseAbility->CanActivateAbilityForItem(Spec.Handle, ActorInfo, this)
						: Ability->CanActivateAbility(Spec.Handle, ActorInfo);
					bEnabled |= bCanActivate;
				}
			}
			if (TriggerCount == 0)
			{
				UE_LOG(LogTer, Warning, TEXT("Item '%s' action '%s' has no granted GameplayEvent ability."), *GetNameSafe(Definition), *Tag.ToString());
			}
			if (ResponseCount > 1)
			{
				UE_LOG(LogTer, Warning, TEXT("Item '%s' action '%s' has %d responding ability specs; expected one."), *GetNameSafe(Definition), *Tag.ToString(), ResponseCount);
			}
			if (ResponseCount == 0)
			{
				continue;
			}
		}
		FTerItemAction& Action = Result.AddDefaulted_GetRef();
		Action.ActionTag = Tag;
		Action.bEnabled = bEnabled;
	}
	return Result;
}

bool UTerItemInstance::RequestAction(UAbilitySystemComponent* AbilitySystem, FGameplayTag ActionTag)
{
	if (ActionTag.MatchesTag(TerItemTags::Action_UI))
	{
		UE_LOG(LogTer, Log, TEXT("Item UI action '%s' requires its explicit system API; selling is not implemented."), *ActionTag.ToString());
		return false;
	}
	FGameplayTagContainer Actions;
	if (Definition)
	{
		for (const UTerItemFragment* Fragment : Definition->Fragments)
		{
			if (Fragment)
			{
				Fragment->GetProvidedActions(Actions);
			}
		}
	}
	return Actions.HasTagExact(ActionTag) && TerItemActionDispatcher::SendActionEvent(AbilitySystem, ActionTag, this) > 0;
}

TArray<FTerItemInfoRow> UTerItemInstance::GetInfoRows() const
{
	return GetInfoRowsWithContext(FTerItemInfoContext());
}

TArray<FTerItemInfoRow> UTerItemInstance::GetInfoRowsWithContext(const FTerItemInfoContext& Context) const
{
	TArray<FTerItemInfoRow> Rows;
	if (Definition)
	{
		for (const UTerItemFragment* Fragment : Definition->Fragments)
		{
			if (Fragment)
			{
				Fragment->GetInfoRows(*this, Rows, Context);
			}
		}
	}
	return Rows;
}

UTerItemInstance* UTerItemInstance::Create(UObject* Outer, const UTerItemDefinition* Definition, const int32 StackCount)
{
	if (!IsValid(Outer))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create ItemInstance: Outer is invalid."));
		return nullptr;
	}

	if (!IsValid(Definition))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create ItemInstance: Definition is invalid."));
		return nullptr;
	}

	const int32 MaxStackCount = Definition->GetMaxStackCount();
	if (StackCount < 1 || StackCount > MaxStackCount)
	{
		UE_LOG(
			LogTer,
			Error,
			TEXT("Cannot create ItemInstance for '%s': StackCount %d is outside the valid range [1, %d]."),
			*GetNameSafe(Definition),
			StackCount,
			MaxStackCount);
		return nullptr;
	}

	UTerItemInstance* Instance = NewObject<UTerItemInstance>(Outer);
	if (!Instance)
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create ItemInstance for '%s': NewObject failed."), *GetNameSafe(Definition));
		return nullptr;
	}

	Instance->Definition = Definition;
	Instance->StackCount = StackCount;
	Instance->InstanceId = FGuid::NewGuid();
	return Instance->InitializeRuntimeState() ? Instance : nullptr;
}

UTerItemInstance* UTerItemInstance::CreateForRestore(
	UObject* Outer,
	const UTerItemDefinition* Definition,
	const int32 StackCount,
	const FGuid& InInstanceId)
{
	if (!InInstanceId.IsValid())
	{
		UE_LOG(LogTer, Error, TEXT("Cannot restore ItemInstance for '%s': InstanceId is invalid."), *GetNameSafe(Definition));
		return nullptr;
	}

	if (!IsValid(Outer) || !IsValid(Definition) || StackCount < 1 || StackCount > Definition->GetMaxStackCount())
	{
		return nullptr;
	}

	UTerItemInstance* Instance = NewObject<UTerItemInstance>(Outer);
	Instance->Definition = Definition;
	Instance->StackCount = StackCount;
	Instance->InstanceId = InInstanceId;
	return Instance->InitializeRuntimeState() ? Instance : nullptr;
}

bool UTerItemInstance::InitializeRuntimeState()
{
	FString Error;
	if (!Definition->ValidateRuntimeStateDeclarations(Error))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot initialize ItemInstance: %s"), *Error);
		return false;
	}
	bInitializingRuntimeState = true;
	int32 ExpectedStateCount = 0;
	for (const UTerItemFragment* Fragment : Definition->Fragments)
	{
		if (Fragment)
		{
			TArray<TInstancedStruct<FTerItemRuntimeState>> InitialStates;
			Fragment->GetInitialRuntimeState(InitialStates);
			ExpectedStateCount += InitialStates.Num();
			Fragment->OnInstanceCreated(*this);
		}
	}
	bInitializingRuntimeState = false;
	if (RuntimeState.Num() != ExpectedStateCount)
	{
		UE_LOG(LogTer, Warning, TEXT("Item '%s' creation hooks did not initialize all declared RuntimeState types. Call Super::OnInstanceCreated."),
			*GetNameSafe(Definition));
		return false;
	}
	return true;
}

void UTerItemInstance::AddInitialRuntimeState(const TInstancedStruct<FTerItemRuntimeState>& State)
{
	check(bInitializingRuntimeState);
	RuntimeState.Add(State);
}

bool UTerItemInstance::RestoreRuntimeState(
	const TArray<TInstancedStruct<FTerItemRuntimeState>>& SavedState, FString& OutError)
{
	TArray<TInstancedStruct<FTerItemRuntimeState>> DeclaredStates;
	for (const UTerItemFragment* Fragment : Definition->Fragments)
	{
		if (Fragment)
		{
			Fragment->GetInitialRuntimeState(DeclaredStates);
		}
	}
	TSet<const UScriptStruct*> SeenTypes;
	for (const auto& State : SavedState)
	{
		const UScriptStruct* Type = State.GetScriptStruct();
		const int32 Index = RuntimeState.IndexOfByPredicate([Type](const auto& Default) { return Default.GetScriptStruct() == Type; });
		const bool bDeclared = DeclaredStates.ContainsByPredicate([Type](const auto& Default) { return Default.GetScriptStruct() == Type; });
		if (!State.IsValid() || !bDeclared || Index == INDEX_NONE || SeenTypes.Contains(Type))
		{
			OutError = FString::Printf(TEXT("Item '%s' saved RuntimeState type '%s' is invalid, undeclared or duplicated."),
				*GetNameSafe(Definition), *GetNameSafe(Type));
			return false;
		}
		SeenTypes.Add(Type);
	}
	for (const auto& State : SavedState)
	{
		const int32 Index = RuntimeState.IndexOfByPredicate([&State](const auto& Default)
		{
			return Default.GetScriptStruct() == State.GetScriptStruct();
		});
		RuntimeState[Index] = State;
	}
	return true;
}

bool UTerItemInstance::SetStackCount(const int32 NewStackCount)
{
	if (!Definition || NewStackCount < 1 || NewStackCount > Definition->GetMaxStackCount())
	{
		return false;
	}

	StackCount = NewStackCount;
	return true;
}
