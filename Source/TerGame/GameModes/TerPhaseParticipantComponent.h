// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Abilities/GameplayAbilityTypes.h"
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"

#include "TerPhaseParticipantComponent.generated.h"

class UAbilitySystemComponent;
class UTerGamePhaseDefinition;

/** Registers an ASC-owning actor as a participant in the active Ter phase. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPhaseParticipantComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPhaseParticipantComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	void ApplyPhaseDefinition(const UTerGamePhaseDefinition* PhaseDefinition);
	void ClearActivePhaseDefinition(const UTerGamePhaseDefinition* PhaseDefinition);

	/** Phase-owned effects survive player rest/respawn recovery, including timed effects. */
	bool OwnsActiveGameplayEffect(FActiveGameplayEffectHandle Handle) const
	{
		return ActiveGameplayEffectHandles.Contains(Handle);
	}

	/** Read-only runtime summary used by the persistent Ter debug overlay. */
	FString GetDebugSummary() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UAbilitySystemComponent* GetAbilitySystemComponent() const;
	void ClearAppliedGAS();

	TWeakObjectPtr<const UTerGamePhaseDefinition> ActivePhaseDefinition;
	TArray<FActiveGameplayEffectHandle> ActiveGameplayEffectHandles;
	TArray<FGameplayAbilitySpecHandle> GrantedAbilityHandles;
};
