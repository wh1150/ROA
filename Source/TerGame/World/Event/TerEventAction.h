#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TerEventAction.generated.h"

class APawn;
class ATerEventTrigger;

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventExecutionContext
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Event")
	TObjectPtr<ATerEventTrigger> Trigger = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Event")
	TObjectPtr<APawn> PlayerPawn = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|World Event")
	TObjectPtr<UWorld> World = nullptr;
};

/**
 * Authored inline on a trigger; execution is synchronous and failure does not stop later actions.
 * Inline action property Categories must differ from the trigger category (Ter|World Event).
 * This preserves the 2026-10-30 Details panel infinite-loop fix (d8d2957b2).
 */
UCLASS(Abstract, Blueprintable, BlueprintType, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerEventAction : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override;

	UFUNCTION(BlueprintNativeEvent, Category="Ter|World Event")
	bool Execute(const FTerEventExecutionContext& Context);
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context);
};
