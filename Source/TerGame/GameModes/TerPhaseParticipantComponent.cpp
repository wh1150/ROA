// Copyright Epic Games, Inc. All Rights Reserved.

#include "GameModes/TerPhaseParticipantComponent.h"

#include "AbilitySystemInterface.h"
#include "AbilitySystemComponent.h"
#include "GameModes/TerGameFlowSubsystem.h"
#include "GameModes/TerGamePhaseDefinition.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPhaseParticipantComponent)

UTerPhaseParticipantComponent::UTerPhaseParticipantComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UTerPhaseParticipantComponent::BeginPlay()
{
	Super::BeginPlay();

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		if (UTerGameFlowSubsystem* FlowSubsystem = GetWorld()->GetSubsystem<UTerGameFlowSubsystem>())
		{
			FlowSubsystem->RegisterParticipant(this);
		}
	}
}

void UTerPhaseParticipantComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		if (UTerGameFlowSubsystem* FlowSubsystem = GetWorld()->GetSubsystem<UTerGameFlowSubsystem>())
		{
			FlowSubsystem->UnregisterParticipant(this);
		}
	}

	ClearAppliedGAS();
	Super::EndPlay(EndPlayReason);
}

UAbilitySystemComponent* UTerPhaseParticipantComponent::GetAbilitySystemComponent() const
{
	if (const IAbilitySystemInterface* AbilitySystemInterface = Cast<IAbilitySystemInterface>(GetOwner()))
	{
		return AbilitySystemInterface->GetAbilitySystemComponent();
	}

	return nullptr;
}

void UTerPhaseParticipantComponent::ApplyPhaseDefinition(const UTerGamePhaseDefinition* PhaseDefinition)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !PhaseDefinition || ActivePhaseDefinition.Get() == PhaseDefinition)
	{
		return;
	}

	ClearAppliedGAS();

	UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent();
	if (!AbilitySystemComponent)
	{
		return;
	}

	for (const TSubclassOf<UGameplayEffect>& GameplayEffectClass : PhaseDefinition->GameplayEffectsToApply)
	{
		if (!GameplayEffectClass)
		{
			continue;
		}

		FGameplayEffectContextHandle EffectContext = AbilitySystemComponent->MakeEffectContext();
		EffectContext.AddSourceObject(GetOwner());
		const FGameplayEffectSpecHandle EffectSpec = AbilitySystemComponent->MakeOutgoingSpec(GameplayEffectClass, 1.0f, EffectContext);
		if (EffectSpec.IsValid())
		{
			const FActiveGameplayEffectHandle ActiveEffectHandle = AbilitySystemComponent->ApplyGameplayEffectSpecToSelf(*EffectSpec.Data.Get());
			if (ActiveEffectHandle.IsValid())
			{
				ActiveGameplayEffectHandles.Add(ActiveEffectHandle);
			}
		}
	}

	for (const FTerPhaseAbilityGrant& AbilityGrant : PhaseDefinition->GameplayAbilitiesToGrant)
	{
		if (!AbilityGrant.Ability)
		{
			continue;
		}

		FGameplayAbilitySpec AbilitySpec(AbilityGrant.Ability, FMath::Max(1, AbilityGrant.AbilityLevel));
		AbilitySpec.SourceObject = GetOwner();
		const FGameplayAbilitySpecHandle AbilityHandle = AbilitySystemComponent->GiveAbility(AbilitySpec);
		if (AbilityHandle.IsValid())
		{
			GrantedAbilityHandles.Add(AbilityHandle);
			if (AbilityGrant.bActivateOnEnter)
			{
				AbilitySystemComponent->TryActivateAbility(AbilityHandle);
			}
		}
	}

	ActivePhaseDefinition = PhaseDefinition;
}

void UTerPhaseParticipantComponent::ClearActivePhaseDefinition(const UTerGamePhaseDefinition* PhaseDefinition)
{
	if (!PhaseDefinition || ActivePhaseDefinition.Get() == PhaseDefinition)
	{
		ClearAppliedGAS();
	}
}

FString UTerPhaseParticipantComponent::GetDebugSummary() const
{
	const AActor* OwnerActor = GetOwner();
	const UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent();
	const FString OwnerName = OwnerActor ? OwnerActor->GetName() : TEXT("<none>");
	const FString PhaseName = ActivePhaseDefinition.IsValid() && ActivePhaseDefinition->PhaseTag.IsValid()
		? ActivePhaseDefinition->PhaseTag.ToString()
		: TEXT("<none>");

	return FString::Printf(
		TEXT("%s | ASC:%s | GA:%d | GE:%d | Phase:%s"),
		*OwnerName,
		AbilitySystemComponent ? TEXT("Yes") : TEXT("No"),
		GrantedAbilityHandles.Num(),
		ActiveGameplayEffectHandles.Num(),
		*PhaseName);
}

void UTerPhaseParticipantComponent::ClearAppliedGAS()
{
	if (UAbilitySystemComponent* AbilitySystemComponent = GetAbilitySystemComponent())
	{
		for (const FActiveGameplayEffectHandle& Handle : ActiveGameplayEffectHandles)
		{
			if (Handle.IsValid())
			{
				AbilitySystemComponent->RemoveActiveGameplayEffect(Handle);
			}
		}

		for (const FGameplayAbilitySpecHandle& Handle : GrantedAbilityHandles)
		{
			if (Handle.IsValid())
			{
				AbilitySystemComponent->ClearAbility(Handle);
			}
		}
	}

	ActiveGameplayEffectHandles.Reset();
	GrantedAbilityHandles.Reset();
	ActivePhaseDefinition.Reset();
}
