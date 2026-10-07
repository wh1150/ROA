#pragma once

#include "Combat/Damage/TerDamageTypes.h"
#include "Components/ActorComponent.h"
#include "TerCombatComponent.generated.h"

class UAbilitySystemComponent;
class UTerPoiseComponent;
struct FTerCombatHitData;

UENUM(BlueprintType)
enum class ETerCombatReaction : uint8
{
	None,
	GuardBroken,
	PoiseBroken,
	ArmorDepleted,
	Death
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FTerCombatReactionDelegate,
	ETerCombatReaction, Reaction,
	FVector, AttackDirection);

/** Coordinates combat reactions, action cancellation, state tags, and player regenerative-armor recovery. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerCombatComponent();

	void InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent);
	void UninitializeFromAbilitySystem();
	void HandleDamageResolved(
		const FTerCombatHitData& CombatHitData,
		const FTerDamageResolution& Resolution);

	UFUNCTION(BlueprintCallable, Category="Ter|Combat")
	void FinishReaction();

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsReacting() const { return ActiveReaction != ETerCombatReaction::None; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	bool IsStaggered() const
	{
		return ActiveReaction == ETerCombatReaction::GuardBroken
			|| ActiveReaction == ETerCombatReaction::PoiseBroken
			|| ActiveReaction == ETerCombatReaction::ArmorDepleted;
	}

	UPROPERTY(BlueprintAssignable, Category="Ter|Combat")
	FTerCombatReactionDelegate OnReactionRequested;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float ArmorRecoveryDelay = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float ArmorRecoveryRatePerSecond = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.01"))
	float ArmorRecoveryTickInterval = 0.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float BrokenArmorRecoveryDelay = 5.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0", ClampMax="1.0"))
	float BrokenArmorRecoveryRatio = 0.25f;

private:
	void BeginReaction(ETerCombatReaction Reaction, const FVector& AttackDirection);
	void EnterDeath(const FVector& AttackDirection);
	void ScheduleArmorRecovery();
	void BeginArmorRecovery();
	void RecoverArmorTick();
	void RecoverBrokenArmor();
	void ClearArmorRecoveryTimers();
	void ClearOwnedStateTags();

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;
	TWeakObjectPtr<UTerPoiseComponent> PoiseComponent;
	ETerCombatReaction ActiveReaction = ETerCombatReaction::None;
	bool bDead = false;
	bool bRegenerativeArmorBroken = false;
	FTimerHandle ArmorRecoveryDelayTimerHandle;
	FTimerHandle ArmorRecoveryTickTimerHandle;
	FTimerHandle BrokenArmorRecoveryTimerHandle;
};
