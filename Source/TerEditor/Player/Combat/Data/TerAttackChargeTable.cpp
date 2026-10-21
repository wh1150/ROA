#include "TerAttackChargeTable.h"

#include "DataTableEditorUtils.h"
#include "Player/Combat/Data/TerAttackChargeTableRow.h"

#include "Engine/DataTable.h"
#include "Parser/SheetParserUtils.h"
#include "Player/Combat/Data/TerAttackChargeData.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Combat/Data/TerAttackMotionTableRow.h"
#include "Player/Combat/Data/TerChargeMotionData.h"
#include "String/LexFromString.h"
#include "TerAttackSheetUtils.h"

bool UTerAttackChargeTable::OnParseComplete(FString& OutError)
{
	if (!IsValid(TargetTable) || TargetTable->GetRowStruct() != FTerAttackChargeTableRow::StaticStruct())
	{
		OutError = TEXT("Target Table must be assigned and use FTerAttackChargeTableRow.");
		return false;
	}
	const FString Folder = SheetParserUtils::TrimCell(DataAssetDirectory.Path);
	const FString MotionFolder = SheetParserUtils::TrimCell(ChargeMotionDirectory.Path);
	if (!FPackageName::IsValidLongPackageName(Folder) || !FPackageName::IsValidLongPackageName(MotionFolder))
	{
		OutError = TEXT("Data Asset Directory and Charge Motion Directory must be valid package paths.");
		return false;
	}
	if (!TerAttackSheetUtils::ValidateAttackTable(AttackTable, OutError) ||
		!TerAttackSheetUtils::ValidateHeaders(GetHeaders(),
			{TEXT("RowName"), TEXT("ChargeDuration"), TEXT("ChargeMotion"), TEXT("ChargeAttack")}, OutError))
	{
		return false;
	}
	struct FParsedCharge
	{
		FName RowName;
		UTerAttackMotionData* Attack;
		float Duration;
		UTerChargeMotionData* Motion;
		UTerAttackMotionData* ChargeAttack;
	};
	TArray<FParsedCharge> Charges;
	TSet<FName> RowNames;
	for (int32 Index = 0; Index < GetRowCount(); ++Index)
	{
		TMap<FString, FString> Row;
		if (!GetRowAt(Index, Row))
		{
			OutError = FString::Printf(TEXT("Could not read row %d."), Index + 1);
			return false;
		}
		const FString Name = SheetParserUtils::TrimCell(Row.FindRef(TEXT("RowName")));
		if (SheetParserUtils::IsUnsetValue(Name))
		{
			continue;
		}
		FParsedCharge Charge;
		Charge.RowName = FName(*Name);
		if (RowNames.Contains(Charge.RowName))
		{
			OutError = FString::Printf(TEXT("Duplicate RowName: %s"), *Name);
			return false;
		}
		RowNames.Add(Charge.RowName);
		if (!TerAttackSheetUtils::ValidateAsset(Folder, Charge.RowName, UTerAttackChargeData::StaticClass(), OutError))
		{
			return false;
		}
		Charge.Attack = TerAttackSheetUtils::FindAttack(AttackTable, Name, OutError);
		if (!Charge.Attack)
		{
			return false;
		}
		if (Charge.Attack->BurstType != ETerBurstType::Charge)
		{
			OutError = FString::Printf(TEXT("Root row %s must have BurstType Charge."), *Name);
			return false;
		}
		const FString Duration = SheetParserUtils::TrimCell(Row.FindRef(TEXT("ChargeDuration")));
		if (!LexTryParseString(Charge.Duration, *Duration) || !FMath::IsFinite(Charge.Duration) || Charge.Duration <= 0.0f)
		{
			OutError = FString::Printf(TEXT("Invalid ChargeDuration in row %s: %s"), *Name, *Duration);
			return false;
		}
		Charge.ChargeAttack = TerAttackSheetUtils::FindAttack(AttackTable,
			SheetParserUtils::TrimCell(Row.FindRef(TEXT("ChargeAttack"))), OutError);
		if (!Charge.ChargeAttack)
		{
			return false;
		}
		const FName MotionName(*SheetParserUtils::TrimCell(Row.FindRef(TEXT("ChargeMotion"))));
		const FString MotionPath = UPathDataLoadHelper::MakeAssetReferencePath(MotionFolder,
			SheetParserUtils::MakeGeneratedAssetName(TEXT("DA_{0}"), MotionName));
		Charge.Motion = LoadObject<UTerChargeMotionData>(nullptr, *MotionPath, nullptr, LOAD_NoWarn);
		if (!Charge.Motion)
		{
			OutError = FString::Printf(TEXT("Charge motion not found for row %s: %s. Import the charge motion sheet first."), *Name, *MotionPath);
			return false;
		}
		Charges.Add(Charge);
	}
	TArray<UTerAttackChargeData*> Assets;
	for (const FParsedCharge& Charge : Charges)
	{
		UTerAttackChargeData* Asset = SheetParserUtils::GetOrCreateDataAsset<UTerAttackChargeData>(Folder, TEXT("DA_{0}"), Charge.RowName);
		if (!Asset)
		{
			OutError = FString::Printf(TEXT("Could not create charge settings: %s"), *Charge.RowName.ToString());
			return false;
		}
		Assets.Add(Asset);
	}
	// This sheet owns charge links; rows removed from it must not retain old settings.
	for (const FName RowName : AttackTable->GetRowNames())
	{
		UTerAttackMotionData* Attack = AttackTable->FindRow<FTerAttackMotionTableRow>(RowName, TEXT("Charge sheet"))->DataAsset;
		if (Attack && Attack->ChargeData && !RowNames.Contains(RowName))
		{
			Attack->Modify();
			Attack->ChargeData = nullptr;
			Attack->MarkPackageDirty();
		}
	}
	FDataTableEditorUtils::BroadcastPreChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	TargetTable->Modify();
	TargetTable->EmptyTable();
	for (int32 Index = 0; Index < Charges.Num(); ++Index)
	{
		const FParsedCharge& Charge = Charges[Index];
		UTerAttackChargeData* Asset = Assets[Index];
		Asset->Modify();
		Asset->ChargeDuration = Charge.Duration;
		Asset->ChargeMotion = Charge.Motion;
		Asset->ChargeAttack = Charge.ChargeAttack;
		Asset->MarkPackageDirty();
		FTerAttackChargeTableRow TableRow;
		TableRow.DataAsset = Asset;
		TargetTable->AddRow(Charge.RowName, TableRow);
		Charge.Attack->Modify();
		Charge.Attack->ChargeData = Asset;
		Charge.Attack->MarkPackageDirty();
	}
	TargetTable->HandleDataTableChanged();
	TargetTable->MarkPackageDirty();
	FDataTableEditorUtils::BroadcastPostChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	OutError.Reset();
	return true;
}
