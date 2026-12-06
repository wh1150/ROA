#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerEventEquipItem.generated.h"

class APawn;
class UTerItemDefinition;
class ATerPlayerState;
struct FStreamableHandle;
struct FTerWorldResetMessage;

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventEquipItemPayload
{
	GENERATED_BODY()

	/** Grants one only when no instance of this definition is owned. Loaded asynchronously on demand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equip Item Action")
	TSoftObjectPtr<UTerItemDefinition> ItemDefinition;

	/** Success means equipment request acceptance, not completion of Equipped bundle loading. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equip Item Action")
	bool bEquipImmediately = true;

	/** Required only when bEquipImmediately is true. A rejected equip keeps any newly granted item. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equip Item Action", meta=(EditCondition="bEquipImmediately"))
	FTerEquipmentSlot Slot;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventAssignQuickBarItemPayload
{
	GENERATED_BODY()

	/** Uses an owned instance, or grants one if none is owned. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="QuickBar Action")
	TSoftObjectPtr<UTerItemDefinition> ItemDefinition;

	/** Zero-based index into the player's QuickBar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="QuickBar Action", meta=(ClampMin="0"))
	int32 SlotIndex = 0;
};

namespace TerEventEquipItem
{
	/** Resident-definition step shared by async requests. Never loads synchronously; keeps grants on equip failure. */
	TERGAME_API bool Execute(APawn* Player, const FTerEventEquipItemPayload& Payload, FText& Error,
		TFunction<bool()> IsCurrent = TFunction<bool()>());
}

/** Loads an item definition for one equip or QuickBar invocation and tracks its lifetime. */
UCLASS()
class TERGAME_API UTerEventEquipItemOperation : public UObject
{
	GENERATED_BODY()

public:
	/** Returns immediate result, or true when an asynchronous load was started. Callback may run inline. */
	bool Start(AActor* ExecutionOwner, APawn* Player, const FTerEventEquipItemPayload& Payload,
		TFunction<void(bool, FText)> Completion);
	bool Start(AActor* ExecutionOwner, APawn* Player, const FTerEventAssignQuickBarItemPayload& Payload,
		TFunction<void(bool, FText)> Completion);
	void Cancel();
	bool IsPending() const;
	virtual void BeginDestroy() override;

private:
	using FApplyItem = TFunction<bool(APawn*, FText&, TFunction<bool()>)>;

	bool StartItem(AActor* ExecutionOwner, APawn* Player, const TSoftObjectPtr<UTerItemDefinition>& Definition,
		FApplyItem Apply, TFunction<void(bool, FText)> Completion);
	bool ApplyLoadedItem();
	void DefinitionLoaded();
	void Finish(bool bSuccess, FText Error);
	void Cleanup();
	bool IsPlayerCurrent() const;
	void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);

	UFUNCTION()
	void HandleActorEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);

	UPROPERTY(Transient)
	TSoftObjectPtr<UTerItemDefinition> ItemDefinition;

	TWeakObjectPtr<AActor> RequestOwner;
	TWeakObjectPtr<APawn> PlayerPawn;
	TWeakObjectPtr<ATerPlayerState> PlayerState;
	TWeakObjectPtr<UWorld> RequestWorld;
	TSharedPtr<FStreamableHandle> DefinitionLoad;
	FGameplayMessageListenerHandle ResetListener;
	FApplyItem ApplyItem;
	TFunction<void(bool, FText)> OnCompleted;
	bool bPending = false;
};
