#pragma once

#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "TerGameplayAbility_EquipmentScript.generated.h"

struct FStreamableHandle;

/** Authority-only scripted passive lifetime: source keys, events and optional async presentation residency. */
UCLASS(Abstract)
class TERGAME_API UTerGameplayAbility_EquipmentScript : public UTerGameplayAbility_EquipmentPassive
{
	GENERATED_BODY()
public:
	UTerGameplayAbility_EquipmentScript();
	virtual void OnAvatarSet(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	UPROPERTY(EditDefaultsOnly, Category="Equipment|Events", meta=(Categories="Ter.Player.Event"))
	FGameplayTagContainer EventTags;

	virtual bool StartScript(FName ItemRowName, FGameplayTag SetTag) { return true; }
	virtual void StopScript() {}
	virtual void HandleScriptEvent(FGameplayTag EventTag, const FGameplayEventData& Payload) {}
	bool IsScriptRunning() const;
	UAbilitySystemComponent* GetScriptASC() const { return ScriptASC.Get(); }
	AActor* GetScriptAvatar() const { return ScriptAvatar.Get(); }
	uint32 GetScriptGeneration() const { return ScriptGeneration; }

private:
	void ReceiveEvent(FGameplayTag EventTag, const FGameplayEventData* Payload);
	void HandleDeadTag(FGameplayTag Tag, int32 Count);
	UFUNCTION()
	void HandleAvatarEndPlay(AActor* Actor, EEndPlayReason::Type Reason);

	TWeakObjectPtr<UAbilitySystemComponent> ScriptASC;
	TWeakObjectPtr<AActor> ScriptAvatar;
	FDelegateHandle EventHandle;
	FDelegateHandle DeadHandle;
	TSharedPtr<FStreamableHandle> PresentationHandle;
	FGameplayTagContainer SubscribedTags;
	uint32 ScriptGeneration = 0;
	bool bScriptRunning = false;
	bool bHandlingEvent = false;
};
