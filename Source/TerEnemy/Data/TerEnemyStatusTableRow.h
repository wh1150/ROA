#pragma once

#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "TerEnemyStatusTableRow.generated.h"

USTRUCT(BlueprintType)
struct TERENEMY_API FTerEnemyStatusTableRow : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float MaxHealth = 1000.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1", SheetOptional)) float MaxPoise = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float WeakDamage = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float WeakPoiseDamage = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float StrongDamage = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float StrongPoiseDamage = 0.0f;
};