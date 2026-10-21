#include "TerAttackSheetUtils.h"

#include "Animation/AnimMontage.h"
#include "Engine/DataTable.h"
#include "Parser/SheetParserUtils.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Combat/Data/TerAttackMotionTableRow.h"

bool TerAttackSheetUtils::ValidateHeaders(const TArray<FString>& Headers, const TArray<FString>& Required, FString& OutError)
{
	for (const FString& Header : Required)
	{
		if (!Headers.Contains(Header))
		{
			OutError = FString::Printf(TEXT("Missing required header: %s"), *Header);
			return false;
		}
	}
	return true;
}

bool TerAttackSheetUtils::ValidateAsset(const FString& Folder, const FName RowName, const UClass* AssetClass, FString& OutError)
{
	const FString AssetName = SheetParserUtils::MakeGeneratedAssetName(TEXT("DA_{0}"), RowName);
	const FString PackagePath = UPathDataLoadHelper::MakePackagePath(Folder, AssetName);
	if (RowName.IsNone() || !FPackageName::IsValidLongPackageName(Folder) || !FPackageName::IsValidLongPackageName(PackagePath))
	{
		OutError = FString::Printf(TEXT("Invalid data asset path for row %s: %s"), *RowName.ToString(), *PackagePath);
		return false;
	}
	const FString AssetPath = UPathDataLoadHelper::MakeAssetReferencePath(Folder, AssetName);
	const UObject* Existing = LoadObject<UObject>(nullptr, *AssetPath, nullptr, LOAD_NoWarn);
	if (Existing && !Existing->IsA(AssetClass))
	{
		OutError = FString::Printf(TEXT("An asset of another class already exists: %s"), *AssetPath);
		return false;
	}
	return true;
}

bool TerAttackSheetUtils::ValidateAttackTable(const UDataTable* Table, FString& OutError)
{
	if (!IsValid(Table) || Table->GetRowStruct() != FTerAttackMotionTableRow::StaticStruct())
	{
		OutError = TEXT("Attack Table must use FTerAttackMotionTableRow. Import the root sheet first.");
		return false;
	}
	return true;
}

UTerAttackMotionData* TerAttackSheetUtils::FindAttack(const UDataTable* Table, const FString& RowName, FString& OutError)
{
	const FTerAttackMotionTableRow* Row = Table->FindRow<FTerAttackMotionTableRow>(FName(*RowName), TEXT("Attack sheet"), false);
	if (!Row || !Row->DataAsset)
	{
		OutError = FString::Printf(TEXT("Attack row not found: %s. Import the root sheet first."), *RowName);
		return nullptr;
	}
	return Row->DataAsset;
}

UAnimMontage* TerAttackSheetUtils::FindMontage(const FString& Folder, const FString& Value, FString& OutError)
{
	FString Path = SheetParserUtils::TrimCell(Value);
	if (SheetParserUtils::IsUnsetValue(Path))
	{
		OutError = TEXT("Montage must not be empty.");
		return nullptr;
	}
	if (!Path.StartsWith(TEXT("/")))
	{
		Path = UPathDataLoadHelper::MakeAssetReferencePath(Folder, Path);
	}
	else if (!Path.Contains(TEXT(".")))
	{
		Path += TEXT(".") + FPackageName::GetLongPackageAssetName(Path);
	}
	UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, *Path, nullptr, LOAD_NoWarn);
	if (!Montage)
	{
		OutError = FString::Printf(TEXT("Montage not found: %s"), *Path);
	}
	return Montage;
}
