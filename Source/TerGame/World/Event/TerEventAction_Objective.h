#pragma once

#include "World/Event/TerEventAction.h"
#include "TerEventAction_Objective.generated.h"

UCLASS(meta=(DisplayName="Issue Objective"))
class TERGAME_API UTerEventAction_IssueObjective : public UTerEventAction
{
	GENERATED_BODY()

public:
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Issue Objective")
	FName ObjectiveId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Issue Objective")
	bool bResetProgress = false;
};

UCLASS(meta=(DisplayName="Complete Objective"))
class TERGAME_API UTerEventAction_CompleteObjective : public UTerEventAction
{
	GENERATED_BODY()

public:
	virtual bool Execute_Implementation(const FTerEventExecutionContext& Context) override;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Complete Objective")
	FName ObjectiveId;
};
