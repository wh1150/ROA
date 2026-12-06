#pragma once
#include "CoreMinimal.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayEffectTypes.h"
#include "Items/Equipment/TerEquipmentEffectSource.h"
#include "TerEquipmentEffectRuntime.generated.h"
class UAbilitySystemComponent;
class UTerEquipmentManagerComponent;

struct FTerEquipmentEventApplication
{
	TWeakObjectPtr<UAbilitySystemComponent> Target;
	FActiveGameplayEffectHandle Handle;
	// -1 owns an independent duration handle; positive values own that many shared stacks.
	int32 Stacks = -1;
	int32 EntryIndex = INDEX_NONE;
};

struct FTerEquipmentEventRuntime
{
	/** On the entry's Cooldown.Basis clock. */
	double NextAllowedTime = 0.0;
};


/** One item or active set stage's removable effects and event lifetime. */
UCLASS()
class TERGAME_API UTerEquipmentEffectRuntime : public UObject
{
	GENERATED_BODY()

public:
	void Initialize(UTerEquipmentManagerComponent* Owner, const FTerEquipmentEffectSource& InSource,
	                UObject* InSourceObject);
	bool ApplyEffects(UAbilitySystemComponent* AbilitySystem, const TArray<FGameplayEffectSpecHandle>& Specs);
	void GrantPassiveAbilities();
	void StartEventSubscriptions();
	void RemoveEquipmentEffects();
	int32 CountContributedStacks(UAbilitySystemComponent* Target, FActiveGameplayEffectHandle Handle) const;
	bool IsActive() const { return AppliedAbilitySystem.IsValid(); }
	const FTerEquipmentEffectSource& GetEffectSource() const { return Source; }
	void GetSourceKeys(FName& OutItemRowName, FGameplayTag& OutSetTag) const
	{
		OutItemRowName = Source.ItemRowName;
		OutSetTag = Source.SetTag;
	}

private:
	friend class UTerEquipmentManagerComponent;
	bool BuildRecoverySpecs(UAbilitySystemComponent& AbilitySystem,
		TArray<FGameplayEffectSpecHandle>& OutSpecs, bool& bOutSkippedPassives, FString& OutError);
	bool ReapplyRecoveryEffects(UAbilitySystemComponent* AbilitySystem,
		const TArray<FGameplayEffectSpecHandle>& Specs);
	/** Recovery: removes effects and event subscriptions but keeps granted passive abilities running. */
	void RemoveRecoveryEffects();
	bool HasGrantedPassiveAbilities() const { return !GrantedPassiveAbilities.IsEmpty(); }
	void StopEventSubscriptions();
	void HandleEquipmentEvent(FGameplayTag EventTag, const FGameplayEventData* Payload);
	class UTerTimeControlSubsystem* GetTimeControl() const;
	/** Current time on the entry's Cooldown basis. */
	double GetCooldownTime(const FTerEquipmentEffectDefinition& Entry) const;
	void HandleDurationEffectRemoved(const FGameplayEffectRemovalInfo& RemovalInfo, int32 EntryIndex, uint32 Generation);
	int32 CountOwnedEventStacks(UAbilitySystemComponent* Target, FActiveGameplayEffectHandle Handle) const;
	UPROPERTY()
	FTerEquipmentEffectSource Source;
	
	UPROPERTY()
	TObjectPtr<UObject> SourceObject;
	
	UPROPERTY()
	TObjectPtr<UTerEquipmentManagerComponent> Manager;
	
	FGameplayTagContainer EventFilter;
	FDelegateHandle EventDelegate;
	TArray<FTerEquipmentEventRuntime> EventRuntime;
	TArray<FTerEquipmentEventApplication> EventApplications;
	uint32 EventGeneration = 0;
	bool bEventSubscriptionsActive = false;
	bool bHandlingEvent = false;

	UPROPERTY(Transient)
	TWeakObjectPtr<UAbilitySystemComponent> AppliedAbilitySystem;

	UPROPERTY(Transient)
	TArray<FActiveGameplayEffectHandle> AppliedEffects;

	UPROPERTY(Transient)
	TArray<FGameplayAbilitySpecHandle> GrantedPassiveAbilities;
};
