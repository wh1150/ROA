// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentInstance.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Engine/World.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "GameplayEffect.h"
#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemRowData.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "System/TerAssetManager.h"
#include "TransformMotion/TerPresentationActor.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"

bool UTerEquipmentInstance::TryResolveLoadedEquippedAssets(
	const UTerItemDefinition* ItemDefinition,
	FString& OutError,
	TArray<TObjectPtr<UObject>>* OutAssets)
{
	if (OutAssets) OutAssets->Reset();
	OutError.Reset();
	if (!IsValid(ItemDefinition))
	{
		OutError = TEXT("ItemDefinition is invalid.");
		return false;
	}

	TArray<FSoftObjectPath> EquippedPaths;
	const FPrimaryAssetId DefinitionId = ItemDefinition->GetPrimaryAssetId();
	if (!DefinitionId.IsValid()
		|| !UTerAssetManager::Get().GetPrimaryAssetLoadList(EquippedPaths, DefinitionId, { FTerBundles::Equipped }, false))
	{
		OutError = FString::Printf(TEXT("ItemDefinition '%s' with PrimaryAssetId '%s' is not registered."),
			*GetNameSafe(ItemDefinition), *DefinitionId.ToString());
		return false;
	}
	for (const FSoftObjectPath& Path : EquippedPaths)
	{
		UObject* Asset = Path.ResolveObject();
		if (!Asset)
		{
			OutError = FString::Printf(TEXT("Equipped asset '%s' is not loaded."), *Path.ToString());
			if (OutAssets) OutAssets->Reset();
			return false;
		}
		if (OutAssets) OutAssets->Add(Asset);
	}
	return true;
}

UTerEquipmentInstance* UTerEquipmentInstance::Create(
	UTerEquipmentManagerComponent* Outer,
	const FTerEquipmentSlot InEquipmentSlot,
	const UTerItemDefinition* InSourceItemDefinition,
	TSubclassOf<ATerPresentationActor> InResolvedPresentationActorClass,
	UTerItemInstance* InSourceItemInstance)
{
	if (!IsValid(Outer))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance: EquipmentManagerComponent outer is invalid."));
		return nullptr;
	}

	if (!InEquipmentSlot.IsValid() || !IsValid(InSourceItemInstance) ||
		!IsValid(InSourceItemDefinition) || InSourceItemInstance->GetDefinition() != InSourceItemDefinition)
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance: slot or source inventory item is invalid."));
		return nullptr;
	}

	UTerEquipmentInstance* Instance = NewObject<UTerEquipmentInstance>(Outer);
	if (!Instance)
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance for '%s': NewObject failed."), *GetNameSafe(InSourceItemDefinition));
		return nullptr;
	}

	FString ResolveError;
	if (!TryResolveLoadedEquippedAssets(InSourceItemDefinition, ResolveError, &Instance->EquippedAssets))
	{
		UE_LOG(LogTer, Error, TEXT("Cannot create EquipmentInstance for '%s': %s"), *GetNameSafe(InSourceItemDefinition), *ResolveError);
		return nullptr;
	}
	Instance->EquipmentSlotType = InEquipmentSlot;
	Instance->SourceItemInstance = InSourceItemInstance;
	Instance->SourceItemDefinition = InSourceItemDefinition;
	Instance->ResolvedPresentationActorClass = InResolvedPresentationActorClass;
	return Instance;
}

bool UTerEquipmentInstance::ApplyEffects(UAbilitySystemComponent* AbilitySystem, const TArray<FGameplayEffectSpecHandle>& Specs)
{
	if (!AbilitySystem || !AbilitySystem->IsOwnerActorAuthoritative())
	{
		return false;
	}
	AppliedAbilitySystem = AbilitySystem;
	for (const FGameplayEffectSpecHandle& Spec : Specs)
	{
		const FActiveGameplayEffectHandle Handle = Spec.IsValid()
			? AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get()) : FActiveGameplayEffectHandle();
		if (!Handle.IsValid())
		{
			UE_LOG(LogTer, Warning, TEXT("Cannot apply equipment stat effect for '%s'; rolling back staged effects."), *GetNameSafe(SourceItemDefinition));
			RemoveEquipmentEffects();
			return false;
		}
		AppliedEffects.Add(Handle);
	}
	return true;
}

void UTerEquipmentInstance::GrantPassiveAbilities(const UTerItemFragment_EquipmentEffects& Effects)
{
	UAbilitySystemComponent* AbilitySystem = AppliedAbilitySystem.Get();
	if (!AbilitySystem || !AbilitySystem->IsOwnerActorAuthoritative())
	{
		return;
	}
	for (const TSoftClassPtr<UTerGameplayAbility_EquipmentPassive>& Ability : Effects.PassiveAbilities)
	{
		const uint32 Generation = EventGeneration;
		const FGameplayAbilitySpecHandle Handle = AbilitySystem->GiveAbility(FGameplayAbilitySpec(Ability.Get(), 1, INDEX_NONE, this));
		if (Generation != EventGeneration || AppliedAbilitySystem.Get() != AbilitySystem)
		{
			AbilitySystem->CancelAbilityHandle(Handle);
			AbilitySystem->ClearAbility(Handle);
			return;
		}
		GrantedPassiveAbilities.Add(Handle);
	}
}

void UTerEquipmentInstance::StartEventSubscriptions(const UTerItemFragment_EquipmentEffects& Effects)
{
	StopEventSubscriptions();
	UAbilitySystemComponent* ASC = AppliedAbilitySystem.Get();
	if (!ASC || !ASC->IsOwnerActorAuthoritative()) return;
	bEventSubscriptionsActive = true;
	EventRuntime.SetNum(Effects.Effects.Num());
	for (const FTerEquipmentEffectEntry& Entry : Effects.Effects)
		if (Entry.IsEventEffect()) EventFilter.AddTag(Entry.EventTag);
	if (!EventFilter.IsEmpty())
		EventDelegate = ASC->AddGameplayEventTagContainerDelegate(EventFilter,
			FGameplayEventTagMulticastDelegate::FDelegate::CreateUObject(this, &ThisClass::HandleEquipmentEvent));
}

void UTerEquipmentInstance::StopEventSubscriptions()
{
	bEventSubscriptionsActive = false;
	++EventGeneration;
	if (UAbilitySystemComponent* ASC = AppliedAbilitySystem.Get(); ASC && EventDelegate.IsValid())
		ASC->RemoveGameplayEventTagContainerDelegate(EventFilter, EventDelegate);
	EventDelegate.Reset();
	EventFilter.Reset();
	EventRuntime.Reset();
}

int32 UTerEquipmentInstance::CountOwnedEventStacks(UAbilitySystemComponent* Target, FActiveGameplayEffectHandle Handle) const
{
	const auto* Manager = Cast<UTerEquipmentManagerComponent>(GetOuter());
	int32 Count = 0;
	if (Manager)
		for (const auto& Pair : Manager->EquipmentInstances)
			if (Pair.Value)
				for (const FTerEquipmentEventApplication& Application : Pair.Value->EventApplications)
					if (Application.Target == Target && Application.Handle == Handle && Application.Stacks > 0) Count += Application.Stacks;
	return Count;
}

void UTerEquipmentInstance::HandleEquipmentEvent(FGameplayTag EventTag, const FGameplayEventData* Payload)
{
	UAbilitySystemComponent* SourceASC = AppliedAbilitySystem.Get();
	if (!bEventSubscriptionsActive || bHandlingEvent || !Payload || !SourceASC || !SourceASC->IsOwnerActorAuthoritative()) return;
	const auto* Fragment = SourceItemDefinition ? SourceItemDefinition->FindFragment<UTerItemFragment_EquipmentEffects>() : nullptr;
	UWorld* World = SourceASC->GetWorld();
	if (!Fragment || !World) return;
	TGuardValue<bool> HandlingGuard(bHandlingEvent, true);
	const uint32 Generation = EventGeneration;
	// Expired handles carry no contribution and cannot be reused by a new stack lifetime.
	EventApplications.RemoveAll([](const FTerEquipmentEventApplication& Application)
	{
		const UAbilitySystemComponent* Target = Application.Target.Get();
		return !Target || !Target->GetActiveGameplayEffect(Application.Handle);
	});
	const FGameplayEventData Event = *Payload;
	for (int32 Index = 0; Index < Fragment->Effects.Num(); ++Index)
	{
		if (!bEventSubscriptionsActive || Generation != EventGeneration || !EventRuntime.IsValidIndex(Index)) return;
		// No references into mutable runtime arrays survive calls into GAS.
		const FTerEquipmentEffectEntry Entry = Fragment->Effects[Index];
		if (!Entry.IsEventEffect() || !EventTag.MatchesTag(Entry.EventTag) ||
			(!Entry.EventTagConditions.IsEmpty() && !Entry.EventTagConditions.Matches(Event.InstigatorTags)) ||
			World->GetTimeSeconds() < EventRuntime[Index].NextAllowedTime) continue;
		UAbilitySystemComponent* Target = Entry.Target == ETerEquipmentEffectTarget::Self ? SourceASC :
			UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(Event.Target.Get()));
		if (!Target)
		{
			UE_LOG(LogTer, Warning, TEXT("Equipment event '%s': target '%s' has no ASC; skipped."), *EventTag.ToString(), *GetNameSafe(Event.Target.Get()));
			continue;
		}
		FString Error;
		FGameplayEffectSpecHandle Spec;
		const FTerEquipmentEffectRow* Row = Fragment->ResolveEffectRow(Entry, *SourceItemDefinition, Error);
		if (!Row || !Fragment->BuildEventEffectSpec(Entry, *SourceASC, *Target, *SourceItemDefinition, this, Spec, Error))
		{
			UE_LOG(LogTer, Warning, TEXT("Equipment event '%s' skipped: %s"), *EventTag.ToString(), *Error);
			continue;
		}
		if (const FHitResult* Hit = Event.ContextHandle.GetHitResult()) Spec.Data->GetContext().AddHitResult(*Hit, true);
		int32 BeforeStacks = 0;
		if (Entry.Timing == ETerEquipmentEffectTiming::EventStack)
		{
			FGameplayEffectQuery Query;
			Query.CustomMatchDelegate.BindLambda([&Spec, SourceASC](const FActiveGameplayEffect& Active)
			{
				return Active.Spec.Def == Spec.Data->Def && Active.Spec.GetContext().GetOriginalInstigatorAbilitySystemComponent() == SourceASC;
			});
			bool bCompatible = true;
			for (FActiveGameplayEffectHandle Handle : Target->GetActiveEffects(Query))
			{
				const FActiveGameplayEffect* Active = Target->GetActiveGameplayEffect(Handle);
				if (!Active) continue;
				BeforeStacks = Active->Spec.GetStackCount();
				// GAS shares class/source stacks. Never adopt external stacks or silently replace their magnitude.
				bCompatible &= CountOwnedEventStacks(Target, Handle) == BeforeStacks &&
					Active->Spec.SetByCallerTagMagnitudes.OrderIndependentCompareEqual(Spec.Data->SetByCallerTagMagnitudes);
			}
			if (!bCompatible)
			{
				UE_LOG(LogTer, Warning, TEXT("Equipment event stack '%s' conflicts with external ownership or different magnitudes; skipped."), *GetNameSafe(Spec.Data->Def));
				continue;
			}
		}
		const double PreviousCooldown = EventRuntime[Index].NextAllowedTime;
		EventRuntime[Index].NextAllowedTime = World->GetTimeSeconds() + Row->CooldownSeconds;
		const FActiveGameplayEffectHandle Handle = SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), Target);
		const bool bSuccess = Handle.WasSuccessfullyApplied();
		int32 Contribution = -1;
		if (Entry.Timing == ETerEquipmentEffectTiming::EventStack)
		{
			const FActiveGameplayEffect* Active = Target->GetActiveGameplayEffect(Handle);
			// Reentrant unequip can remove previous contributions during Apply. Compare with the live
			// ledger, not the pre-Apply count, so the newly returned stack is still cleaned up.
			Contribution = Active ? FMath::Max(0, Active->Spec.GetStackCount() - CountOwnedEventStacks(Target, Handle)) : 0;
		}
		if (!bEventSubscriptionsActive || Generation != EventGeneration)
		{
			if (Handle.IsValid() && Contribution != 0) Target->RemoveActiveGameplayEffect(Handle, Contribution);
			return;
		}
		if (!bSuccess)
		{
			EventRuntime[Index].NextAllowedTime = PreviousCooldown;
			UE_LOG(LogTer, Warning, TEXT("Equipment event GE '%s' was rejected."), *GetNameSafe(Spec.Data->Def));
		}
		else if (Handle.IsValid() && Contribution != 0)
		{
			FTerEquipmentEventApplication* Existing = EventApplications.FindByPredicate([Target, Handle](const FTerEquipmentEventApplication& Application)
			{ return Application.Target == Target && Application.Handle == Handle; });
			if (Existing && Contribution > 0) Existing->Stacks += Contribution;
			else EventApplications.Add({Target, Handle, Contribution});
		}
	}
}

void UTerEquipmentInstance::RemoveEquipmentEffects()
{
	StopEventSubscriptions();
	UAbilitySystemComponent* AbilitySystem = AppliedAbilitySystem.Get();
	AppliedAbilitySystem.Reset();
	const TArray<FGameplayAbilitySpecHandle> Abilities = MoveTemp(GrantedPassiveAbilities);
	const TArray<FActiveGameplayEffectHandle> Effects = MoveTemp(AppliedEffects);
	const TArray<FTerEquipmentEventApplication> Applications = MoveTemp(EventApplications);
	if (AbilitySystem && AbilitySystem->IsOwnerActorAuthoritative())
	{
		for (const FGameplayAbilitySpecHandle Handle : Abilities)
		{
			AbilitySystem->CancelAbilityHandle(Handle);
			AbilitySystem->ClearAbility(Handle);
		}
		for (const FActiveGameplayEffectHandle Handle : Effects) AbilitySystem->RemoveActiveGameplayEffect(Handle);
	}
	for (const FTerEquipmentEventApplication& Application : Applications)
		if (UAbilitySystemComponent* Target = Application.Target.Get(); Target && Target->IsOwnerActorAuthoritative())
			Target->RemoveActiveGameplayEffect(Application.Handle, Application.Stacks);
}
