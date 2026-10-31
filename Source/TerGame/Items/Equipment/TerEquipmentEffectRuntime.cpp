// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentEffectRuntime.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Engine/World.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "GameplayEffect.h"
#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Equipment/TerEquipmentValidation.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemRowData.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "System/TerAssetManager.h"
#include "TransformMotion/TerPresentationActor.h"
#include "TerLogChannels.h"
#include "UObject/UObjectGlobals.h"


void UTerEquipmentEffectRuntime::Initialize(UTerEquipmentManagerComponent* Owner,
                                            const FTerEquipmentEffectSource& InSource, UObject* InSourceObject)
{
	Manager = Owner;
	Source = InSource;
	SourceObject = InSourceObject ? InSourceObject : this;
	Manager->RegisterEffectRuntime(this);
}

bool UTerEquipmentEffectRuntime::ApplyEffects(UAbilitySystemComponent* AbilitySystem,
                                              const TArray<FGameplayEffectSpecHandle>& Specs)
{
	if (!AbilitySystem || !AbilitySystem->IsOwnerActorAuthoritative())
	{
		return false;
	}
	AppliedAbilitySystem = AbilitySystem;
	for (const FGameplayEffectSpecHandle& Spec : Specs)
	{
		const uint32 Generation = EventGeneration;
		const FActiveGameplayEffectHandle Handle = Spec.IsValid()
			                                           ? AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get())
			                                           : FActiveGameplayEffectHandle();
		if (Generation != EventGeneration || AppliedAbilitySystem.Get() != AbilitySystem)
		{
			if (Handle.IsValid()) AbilitySystem->RemoveActiveGameplayEffect(Handle);
			return false;
		}
		if (!Handle.IsValid())
		{
			UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(Source.SourceLabel + TEXT(".Effects"), TEXT("효과 적용이 거부되어 임시 효과를 되돌림")));
			RemoveEquipmentEffects();
			return false;
		}
		AppliedEffects.Add(Handle);
	}
	return true;
}

bool UTerEquipmentEffectRuntime::BuildRecoverySpecs(UAbilitySystemComponent& AbilitySystem,
	TArray<FGameplayEffectSpecHandle>& OutSpecs, bool& bOutSkippedPassives, FString& OutError)
{
	bOutSkippedPassives = false;
	for (const auto& Ability : Source.PassiveAbilities)
	{
		UClass* AbilityClass = Ability.Get();
		if (!AbilityClass || AbilityClass->HasAnyClassFlags(CLASS_Abstract))
		{
			bOutSkippedPassives = true;
			UE_LOG(LogTer, Warning, TEXT("%s: recovery skips a missing, nonresident or abstract passive class: %s"),
				*Source.SourceLabel, *Ability.ToString());
		}
	}
	return Source.BuildEffectSpecs(AbilitySystem, SourceObject, OutSpecs, OutError);
}

bool UTerEquipmentEffectRuntime::ReapplyRecoveryEffects(UAbilitySystemComponent* AbilitySystem,
	const TArray<FGameplayEffectSpecHandle>& Specs)
{
	Manager->RegisterEffectRuntime(this);
	return ApplyEffects(AbilitySystem, Specs);
}

void UTerEquipmentEffectRuntime::GrantPassiveAbilities()
{
	UAbilitySystemComponent* AbilitySystem = AppliedAbilitySystem.Get();
	if (!AbilitySystem || !AbilitySystem->IsOwnerActorAuthoritative())
	{
		return;
	}
	for (int32 Index = 0; Index < Source.PassiveAbilities.Num(); ++Index)
	{
		UClass* AbilityClass = Source.PassiveAbilities[Index].Get();
		if (!AbilityClass || AbilityClass->HasAnyClassFlags(CLASS_Abstract))
		{
			UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(
				Source.SourceLabel + FString::Printf(TEXT(".PassiveAbilities[%d]"), Index),
				!AbilityClass ? TEXT("패시브 클래스가 없거나 로드되지 않아 부여하지 않음") : TEXT("abstract 패시브 클래스는 부여할 수 없음"),
				Source.PassiveAbilities[Index].ToString()));
			continue;
		}
		const uint32 Generation = EventGeneration;
		const FGameplayAbilitySpecHandle Handle = AbilitySystem->GiveAbility(
			FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, SourceObject.Get()));
		if (Generation != EventGeneration || AppliedAbilitySystem.Get() != AbilitySystem)
		{
			AbilitySystem->CancelAbilityHandle(Handle);
			AbilitySystem->ClearAbility(Handle);
			return;
		}
		GrantedPassiveAbilities.Add(Handle);
	}
}

void UTerEquipmentEffectRuntime::StartEventSubscriptions()
{
	StopEventSubscriptions();
	UAbilitySystemComponent* ASC = AppliedAbilitySystem.Get();
	if (!ASC || !ASC->IsOwnerActorAuthoritative()) return;
	bEventSubscriptionsActive = true;
	EventRuntime.SetNum(Source.Effects.Num());
	for (const FTerEquipmentEffectDefinition& Entry : Source.Effects)
		if (TerEquipmentEffects::IsEventEffect(Entry.Timing)) EventFilter.AddTag(Entry.EventTag);
	if (!EventFilter.IsEmpty())
		EventDelegate = ASC->AddGameplayEventTagContainerDelegate(EventFilter,
		                                                          FGameplayEventTagMulticastDelegate::FDelegate::CreateUObject(
			                                                          this, &ThisClass::HandleEquipmentEvent));
}

void UTerEquipmentEffectRuntime::StopEventSubscriptions()
{
	bEventSubscriptionsActive = false;
	++EventGeneration;
	if (UAbilitySystemComponent* ASC = AppliedAbilitySystem.Get(); ASC && EventDelegate.IsValid())
		ASC->RemoveGameplayEventTagContainerDelegate(EventFilter, EventDelegate);
	EventDelegate.Reset();
	EventFilter.Reset();
	EventRuntime.Reset();
}

int32 UTerEquipmentEffectRuntime::CountOwnedEventStacks(UAbilitySystemComponent* Target,
                                                        FActiveGameplayEffectHandle Handle) const
{
	return Manager ? Manager->CountOwnedEffectStacks(Target, Handle) : 0;
}

int32 UTerEquipmentEffectRuntime::CountContributedStacks(UAbilitySystemComponent* Target,
                                                         FActiveGameplayEffectHandle Handle) const
{
	int32 Count = 0;
	for (const auto& Application : EventApplications)
		if (Application.Target == Target && Application.Handle == Handle && Application.Stacks > 0) Count += Application
			.Stacks;
	return Count;
}

void UTerEquipmentEffectRuntime::HandleEquipmentEvent(FGameplayTag EventTag, const FGameplayEventData* Payload)
{
	UAbilitySystemComponent* SourceASC = AppliedAbilitySystem.Get();
	if (!bEventSubscriptionsActive || bHandlingEvent || !Payload || !SourceASC || !SourceASC->
		IsOwnerActorAuthoritative()) return;
	const auto* EffectSource = &Source;
	UWorld* World = SourceASC->GetWorld();
	if (!EffectSource || !World) return;
	TGuardValue<bool> HandlingGuard(bHandlingEvent, true);
	const uint32 Generation = EventGeneration;
	// Expired handles carry no contribution and cannot be reused by a new stack lifetime.
	EventApplications.RemoveAll([](const FTerEquipmentEventApplication& Application)
	{
		const UAbilitySystemComponent* Target = Application.Target.Get();
		return !Target || !Target->GetActiveGameplayEffect(Application.Handle);
	});
	const FGameplayEventData Event = *Payload;
	for (int32 Index = 0; Index < EffectSource->Effects.Num(); ++Index)
	{
		if (!bEventSubscriptionsActive || Generation != EventGeneration || !EventRuntime.IsValidIndex(Index)) return;
		FTerEquipmentEffectDefinition Entry;
		{
			// No references into mutable runtime arrays survive calls into GAS.
			const FTerEquipmentEffectDefinition& Candidate = EffectSource->Effects[Index];
			if (!TerEquipmentEffects::IsEventEffect(Candidate.Timing) || !EventTag.MatchesTag(Candidate.EventTag) ||
				(!Candidate.EventTagConditions.IsEmpty() && !Candidate.EventTagConditions.Matches(Event.InstigatorTags)) ||
				World->GetTimeSeconds() < EventRuntime[Index].NextAllowedTime)
			{
				continue;
			}
			if (Candidate.bMatchEquippedBurstNumber)
			{
				const auto* Equipment = Cast<UTerEquipmentInstance>(SourceObject.Get());
				const FTerEquipmentSlot Slot = Equipment ? Equipment->GetEquipmentSlot() : FTerEquipmentSlot();
				const int32 Number = Slot.SlotIndex == 0 ? TerEquipmentSlots::GetBurstNumber(Slot.SlotType) : 0;
				if (Number == 0 || !EventTag.MatchesTag(TerPlayerEventTags::Burst) || Event.EventMagnitude != static_cast<float>(Number))
				{
					continue;
				}
			}
			Entry = Candidate;
		}
		UAbilitySystemComponent* Target = Entry.Target == ETerEquipmentEffectTarget::Self
			                                  ? SourceASC
			                                  : UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(
				                                  const_cast<AActor*>(Event.Target.Get()));
		if (!Target)
		{
			UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(Entry.SourceLabel + TEXT(".Target"), FString::Printf(TEXT("이벤트 대상 %s에 ASC가 없어 건너뜀"), *GetNameSafe(Event.Target.Get()))));
			continue;
		}
		FString Error;
		if (Entry.Timing == ETerEquipmentEffectTiming::EventDuration)
		{
			FActiveGameplayEffectHandle RefreshHandle;
			float StartTimeDiff = 0.0f;
			if (const FTerEquipmentEventApplication* Existing = EventApplications.FindByPredicate(
				[Index, Target](const FTerEquipmentEventApplication& Application)
				{
					return Application.EntryIndex == Index && Application.Target == Target;
				}))
			{
				if (const FActiveGameplayEffect* Active = Target->GetActiveGameplayEffect(Existing->Handle))
				{
					RefreshHandle = Existing->Handle;
					StartTimeDiff = World->GetTimeSeconds() - Active->StartWorldTime;
				}
			}
			if (RefreshHandle.IsValid())
			{
				if (!EffectSource->ValidateEventEffectTarget(Entry, *Target, Error))
				{
					UE_LOG(LogTer, Warning, TEXT("%s"), *Error);
					continue;
				}
				EventRuntime[Index].NextAllowedTime = World->GetTimeSeconds() + Entry.CooldownSeconds;
				Target->ModifyActiveEffectStartTime(RefreshHandle, StartTimeDiff);
				if (!bEventSubscriptionsActive || Generation != EventGeneration)
				{
					return;
				}
				continue;
			}
		}
		FGameplayEffectSpecHandle Spec;
		if (!EffectSource->BuildEventEffectSpec(Entry, *SourceASC, *Target, SourceObject, Spec, Error))
		{
			UE_LOG(LogTer, Warning, TEXT("%s"), *Error);
			continue;
		}
		if (const FHitResult* Hit = Event.ContextHandle.GetHitResult())
		{
			Spec.Data->GetContext().AddHitResult(*Hit, true);
		}
		int32 BeforeStacks = 0;
		if (Entry.Timing == ETerEquipmentEffectTiming::EventStack)
		{
			FGameplayEffectQuery Query;
			Query.CustomMatchDelegate.BindLambda([&Spec, SourceASC](const FActiveGameplayEffect& Active)
			{
				return Active.Spec.Def == Spec.Data->Def && Active.Spec.GetContext().
				                                                   GetOriginalInstigatorAbilitySystemComponent() ==
					SourceASC;
			});
			bool bCompatible = true;
			for (FActiveGameplayEffectHandle Handle : Target->GetActiveEffects(Query))
			{
				const FActiveGameplayEffect* Active = Target->GetActiveGameplayEffect(Handle);
				if (!Active) continue;
				BeforeStacks = Active->Spec.GetStackCount();
				// GAS shares class/source stacks. Never adopt external stacks or silently replace their magnitude.
				// Duration is not compared: successful applications refresh the whole stack with the last duration (D11).
				bCompatible &= CountOwnedEventStacks(Target, Handle) == BeforeStacks &&
					Active->Spec.SetByCallerTagMagnitudes.OrderIndependentCompareEqual(
						Spec.Data->SetByCallerTagMagnitudes);
			}
			if (!bCompatible)
			{
				UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(Entry.SourceLabel + TEXT(".EffectClass.StackingType"), FString::Printf(TEXT("GE %s의 공유 스택 소유권 또는 크기가 충돌하여 건너뜀"), *GetNameSafe(Spec.Data->Def))));
				continue;
			}
		}
		const double PreviousCooldown = EventRuntime[Index].NextAllowedTime;
		EventRuntime[Index].NextAllowedTime = World->GetTimeSeconds() + Entry.CooldownSeconds;
		const FActiveGameplayEffectHandle Handle = SourceASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), Target);
		const bool bSuccess = Handle.WasSuccessfullyApplied();
		int32 Contribution = -1;
		if (Entry.Timing == ETerEquipmentEffectTiming::EventStack)
		{
			const FActiveGameplayEffect* Active = Target->GetActiveGameplayEffect(Handle);
			// Reentrant unequip can remove previous contributions during Apply. Compare with the live
			// ledger, not the pre-Apply count, so the newly returned stack is still cleaned up.
			Contribution = Active
				               ? FMath::Max(0, Active->Spec.GetStackCount() - CountOwnedEventStacks(Target, Handle))
				               : 0;
		}
		if (!bEventSubscriptionsActive || Generation != EventGeneration)
		{
			if (Handle.IsValid() && Contribution != 0) Target->RemoveActiveGameplayEffect(Handle, Contribution);
			return;
		}
		if (!bSuccess)
		{
			EventRuntime[Index].NextAllowedTime = PreviousCooldown;
			UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(Entry.SourceLabel + TEXT(".EffectClass"), FString::Printf(TEXT("이벤트 효과 %s 적용이 거부됨"), *GetNameSafe(Spec.Data->Def))));
		}
		else if (Handle.IsValid() && Contribution != 0)
		{
			FTerEquipmentEventApplication* Existing = EventApplications.FindByPredicate(
				[Target, Handle](const FTerEquipmentEventApplication& Application)
				{
					return Application.Target == Target && Application.Handle == Handle;
				});
			if (Existing && Contribution > 0) Existing->Stacks += Contribution;
			else EventApplications.Add({Target, Handle, Contribution, Index});
		}
	}
}

void UTerEquipmentEffectRuntime::RemoveEquipmentEffects()
{
	StopEventSubscriptions();
	if (Manager) Manager->UnregisterEffectRuntime(this);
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
