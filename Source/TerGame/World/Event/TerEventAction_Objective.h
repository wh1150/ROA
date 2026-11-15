#pragma once

#include "World/Event/TerEventAction.h"
#include "TerEventAction_Objective.generated.h"

/** Triggers have no Dialogue session, so these immediate Actions always address Main. */
UCLASS(meta=(DisplayName="Issue Main Objective"))
class TERGAME_API UTerEventAction_IssueObjective : public UTerEventAction
{
	GENERATED_BODY()

public:
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Issue Objective Action")
	FName ObjectiveId;
};

UCLASS(meta=(DisplayName="Satisfy Main Sub-Objective"))
class TERGAME_API UTerEventAction_SatisfySubObjective : public UTerEventAction
{
	GENERATED_BODY()

public:
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Satisfy Objective Action")
	FName ObjectiveId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Satisfy Objective Action")
	FName SubObjectiveKey;
};
