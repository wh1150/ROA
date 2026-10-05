#pragma once

#include "Engine/DataTable.h"
#include "TerPlayerAttackData.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerAttackTableRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack")
	FName ComboIndex;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack")
	FName Type;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack")
	float Damage = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack")
	FString Animation;
};
