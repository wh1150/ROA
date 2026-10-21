#include "TerAttackFollowUpTable.h"

#include "DataTableEditorUtils.h"
#include "Player/Combat/Data/TerAttackFollowUpTableRow.h"

#include "Engine/DataTable.h"
#include "Parser/SheetParserUtils.h"
#include "Player/Combat/Data/TerAttackFollowUpData.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Combat/Data/TerAttackMotionTableRow.h"
#include "TerAttackSheetUtils.h"

bool UTerAttackFollowUpTable::OnParseComplete(FString& OutError)
{
	if (!IsValid(TargetTable) || TargetTable->GetRowStruct() != FTerAttackFollowUpTableRow::StaticStruct())
	{
		OutError = TEXT("Target Table must be assigned and use FTerAttackFollowUpTableRow.");
		return false;
	}
	const FString Folder = SheetParserUtils::TrimCell(DataAssetDirectory.Path);
	if (!FPackageName::IsValidLongPackageName(Folder))
	{
		OutError = TEXT("Data Asset Directory must be a valid package path.");
		return false;
	}
	if (!TerAttackSheetUtils::ValidateAttackTable(AttackTable, OutError) ||
		!TerAttackSheetUtils::ValidateHeaders(GetHeaders(), {TEXT("RowName"), TEXT("FollowUpList")}, OutError))
	{
		return false;
	}
	struct FParsedFollowUp
	{
		FName RowName;
		UTerAttackMotionData* Attack;
		TArray<TObjectPtr<UTerAttackMotionData>> Attacks;
	};
	TArray<FParsedFollowUp> FollowUps;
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
		FParsedFollowUp FollowUp;
		FollowUp.RowName = FName(*Name);
		if (RowNames.Contains(FollowUp.RowName))
		{
			OutError = FString::Printf(TEXT("Duplicate RowName: %s"), *Name);
			return false;
		}
		RowNames.Add(FollowUp.RowName);
		if (!TerAttackSheetUtils::ValidateAsset(Folder, FollowUp.RowName, UTerAttackFollowUpData::StaticClass(), OutError))
		{
			return false;
		}
		FollowUp.Attack = TerAttackSheetUtils::FindAttack(AttackTable, Name, OutError);
		if (!FollowUp.Attack)
		{
			return false;
		}
		if (FollowUp.Attack->AttackType != ETerAttackType::Burst || FollowUp.Attack->BurstType != ETerBurstType::FollowUp)
		{
			OutError = FString::Printf(TEXT("Root row %s must have AttackType Burst and BurstType FollowUp."), *Name);
			return false;
		}
		const TArray<FString> Names = SheetParserUtils::ParseStringArray(Row.FindRef(TEXT("FollowUpList")));
		if (Names.IsEmpty())
		{
			OutError = FString::Printf(TEXT("FollowUpList must not be empty in row %s."), *Name);
			return false;
		}
		for (const FString& AttackName : Names)
		{
			UTerAttackMotionData* Attack = TerAttackSheetUtils::FindAttack(AttackTable, AttackName, OutError);
			if (!Attack)
			{
				return false;
			}
			if (Attack->AttackType != ETerAttackType::Burst)
			{
				OutError = FString::Printf(TEXT("Follow-up attack %s in row %s must have AttackType Burst."), *AttackName, *Name);
				return false;
			}
			FollowUp.Attacks.Add(Attack);
		}
		FollowUps.Add(MoveTemp(FollowUp));
	}
	TArray<UTerAttackFollowUpData*> Assets;
	for (const FParsedFollowUp& FollowUp : FollowUps)
	{
		UTerAttackFollowUpData* Asset = SheetParserUtils::GetOrCreateDataAsset<UTerAttackFollowUpData>(Folder, TEXT("DA_{0}"), FollowUp.RowName);
		if (!Asset)
		{
			OutError = FString::Printf(TEXT("Could not create follow-up settings: %s"), *FollowUp.RowName.ToString());
			return false;
		}
		Assets.Add(Asset);
	}
	for (const FName RowName : AttackTable->GetRowNames())
	{
		UTerAttackMotionData* Attack = AttackTable->FindRow<FTerAttackMotionTableRow>(RowName, TEXT("Follow-up sheet"))->DataAsset;
		if (Attack && Attack->FollowUpData && !RowNames.Contains(RowName))
		{
			Attack->Modify();
			Attack->FollowUpData = nullptr;
			Attack->MarkPackageDirty();
		}
	}
	FDataTableEditorUtils::BroadcastPreChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	TargetTable->Modify();
	TargetTable->EmptyTable();
	for (int32 Index = 0; Index < FollowUps.Num(); ++Index)
	{
		const FParsedFollowUp& FollowUp = FollowUps[Index];
		UTerAttackFollowUpData* Asset = Assets[Index];
		Asset->Modify();
		Asset->FollowUpList = FollowUp.Attacks;
		Asset->MarkPackageDirty();
		FTerAttackFollowUpTableRow TableRow;
		TableRow.DataAsset = Asset;
		TargetTable->AddRow(FollowUp.RowName, TableRow);
		FollowUp.Attack->Modify();
		FollowUp.Attack->FollowUpData = Asset;
		FollowUp.Attack->MarkPackageDirty();
	}
	TargetTable->HandleDataTableChanged();
	TargetTable->MarkPackageDirty();
	FDataTableEditorUtils::BroadcastPostChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	OutError.Reset();
	return true;
}
