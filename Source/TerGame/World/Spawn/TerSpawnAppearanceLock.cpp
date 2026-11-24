#include "World/Spawn/TerSpawnAppearanceLock.h"

#include "AIController.h"
#include "AbilitySystemComponent.h"
#include "BrainComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Sight.h"

bool FTerSpawnAppearanceLock::Begin(UAbilitySystemComponent& ASC,
	TFunctionRef<AAIController*()> GetController, TFunctionRef<bool()> IsCurrent)
{
	ASC.AddLooseGameplayTag(TerCombatGameplayTags::State_Appearing);
	if (!IsCurrent())
	{
		return false;
	}

	AAIController* Controller = GetController();
	Brain = Controller ? Controller->GetBrainComponent() : nullptr;
	Perception = Controller ? Controller->GetPerceptionComponent() : nullptr;
	if (UAIPerceptionComponent* PerceptionComponent = Perception.Get())
	{
		bRestoreSight = PerceptionComponent->IsSenseEnabled(UAISense_Sight::StaticClass());
		if (bRestoreSight)
		{
			PerceptionComponent->SetSenseEnabled(UAISense_Sight::StaticClass(), false);
		}
	}

	if (UBrainComponent* BrainComponent = Brain.Get())
	{
		BrainComponent->PauseLogic(TEXT("Spawn appearance"));
	}

	return IsCurrent();
}

bool FTerSpawnAppearanceLock::End(UAbilitySystemComponent* ASC, TFunctionRef<bool()> IsCurrent)
{
	const TWeakObjectPtr<UBrainComponent> LockedBrain = Brain;
	const TWeakObjectPtr<UAIPerceptionComponent> LockedPerception = Perception;
	const bool bEnableSight = bRestoreSight;
	Reset();

	if (ASC)
	{
		ASC->RemoveLooseGameplayTag(TerCombatGameplayTags::State_Appearing);
	}
	if (!IsCurrent())
	{
		return false;
	}

	if (UBrainComponent* BrainComponent = LockedBrain.Get())
	{
		BrainComponent->ResumeLogic(TEXT("Spawn appearance complete"));
	}
	if (!IsCurrent())
	{
		return false;
	}

	if (bEnableSight)
	{
		if (UAIPerceptionComponent* PerceptionComponent = LockedPerception.Get())
		{
			PerceptionComponent->SetSenseEnabled(UAISense_Sight::StaticClass(), true);
			PerceptionComponent->RequestStimuliListenerUpdate();
		}
	}

	return IsCurrent();
}

void FTerSpawnAppearanceLock::Reset()
{
	Brain.Reset();
	Perception.Reset();
	bRestoreSight = false;
}
