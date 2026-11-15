#pragma once

#include "Combat/Damage/TerDamageTypes.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "UObject/Object.h"
#include "TerObjectiveSignal.generated.h"

class APlayerController;
class UAbilitySystemComponent;
struct FGameplayEventData;
struct FTerCombatDefenseMessage;
struct FTerPlayerActionStateMessage;
struct FTerPlayerAttackStartedMessage;
struct FTerObjectiveTargetSignalMessage;
class UTerItemDefinition;

UENUM(BlueprintType)
enum class ETerObjectiveSignalSource : uint8
{
	GameplayEvent,
	DefenseMessage,
	ActionStateMessage,
	AttackStartedMessage,
	TargetReached,
	InteractionCompleted,
	TargetKilled,
	SpawnedEnemyDefeated,
	ItemUsed
};

UENUM(BlueprintType)
enum class ETerObjectiveItemFilter : uint8
{
	Definition,
	Category
};

/** Reusable signal description; message sources have a fixed, type-safe channel and filter. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveSignal
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Signal")
	ETerObjectiveSignalSource Source = ETerObjectiveSignalSource::GameplayEvent;

	/** Exact GameplayEvent tag, or the exact destination action state for ActionStateMessage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Signal")
	FGameplayTag Tag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Signal")
	ETerDamageDefenseResult DefenseResult = ETerDamageDefenseResult::Dodged;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Signal")
	ETerAttackType AttackType = ETerAttackType::Weak;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Signal", meta=(EditCondition="Source == ETerObjectiveSignalSource::ItemUsed", EditConditionHides))
	ETerObjectiveItemFilter ItemFilter = ETerObjectiveItemFilter::Definition;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Signal", meta=(EditCondition="Source == ETerObjectiveSignalSource::ItemUsed && ItemFilter == ETerObjectiveItemFilter::Definition", EditConditionHides))
	TSoftObjectPtr<UTerItemDefinition> ItemDefinition;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective Signal", meta=(Categories="Ter.Item.Category", EditCondition="Source == ETerObjectiveSignalSource::ItemUsed && ItemFilter == ETerObjectiveItemFilter::Category", EditConditionHides))
	FGameplayTag ItemCategory;

	bool IsValid() const;
};

/** Observes one player's signal without owning objective progress, UI or Dialogue state. */
UCLASS()
class TERGAME_API UTerObjectiveSignalObserver : public UObject
{
	GENERATED_BODY()

public:
	bool Start(APlayerController* Player, const FTerObjectiveSignal& Signal, FSimpleDelegate OnSignal, FName TargetId = NAME_None);
	void Stop();
	virtual void BeginDestroy() override;

private:
	void HandleEvent(FGameplayTag Tag, const FGameplayEventData* Data);
	void HandleDefense(FGameplayTag Channel, const FTerCombatDefenseMessage& Message);
	void HandleState(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message);
	void HandleAttack(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message);
	void HandleTarget(FGameplayTag Channel, const FTerObjectiveTargetSignalMessage& Message);
	void Emit();
	bool IsPlayerActor(const AActor* Actor) const;

	TWeakObjectPtr<APlayerController> Player;
	TWeakObjectPtr<UAbilitySystemComponent> ASC;
	FTerObjectiveSignal Definition;
	FName TargetId;
	FGameplayTagContainer EventTags;
	FDelegateHandle EventHandle;
	FGameplayMessageListenerHandle MessageHandle;
	FSimpleDelegate SignalDelegate;
};
