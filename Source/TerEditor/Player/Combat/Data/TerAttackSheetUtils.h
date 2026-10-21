#pragma once

#include "CoreMinimal.h"

class UAnimMontage;
class UDataTable;
class UTerAttackMotionData;

namespace TerAttackSheetUtils
{
	bool ValidateHeaders(const TArray<FString>& Headers, const TArray<FString>& Required, FString& OutError);
	bool ValidateAsset(const FString& Folder, FName RowName, const UClass* AssetClass, FString& OutError);
	bool ValidateAttackTable(const UDataTable* Table, FString& OutError);
	UTerAttackMotionData* FindAttack(const UDataTable* Table, const FString& RowName, FString& OutError);
	UAnimMontage* FindMontage(const FString& Folder, const FString& Value, FString& OutError);
}
