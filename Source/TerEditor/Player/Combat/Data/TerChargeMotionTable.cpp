#include "TerChargeMotionTable.h"

#include "DataTableEditorUtils.h"
#include "Engine/DataTable.h"
#include "Player/Combat/Data/TerChargeMotionTableRow.h"

#include "Animation/AnimMontage.h"
#include "Parser/SheetParserUtils.h"
#include "Player/Combat/Data/TerChargeMotionData.h"
#include "TerAttackSheetUtils.h"

bool UTerChargeMotionTable::OnParseComplete(FString& OutError)
{
	if (!IsValid(TargetTable) || TargetTable->GetRowStruct() != FTerChargeMotionTableRow::StaticStruct())
	{
		OutError = TEXT("Target Table must be assigned and use FTerChargeMotionTableRow.");
		return false;
	}
	const FString Folder = SheetParserUtils::TrimCell(DataAssetDirectory.Path);
	const FString MontageFolder = SheetParserUtils::TrimCell(MontageDirectory.Path);
	if (!FPackageName::IsValidLongPackageName(Folder) || !FPackageName::IsValidLongPackageName(MontageFolder))
	{
		OutError = TEXT("Data Asset Directory and Montage Directory must be valid package paths.");
		return false;
	}
	if (!TerAttackSheetUtils::ValidateHeaders(GetHeaders(),
		{TEXT("RowName"), TEXT("SocketName"), TEXT("StartMotion"), TEXT("LoopMotion")}, OutError))
	{
		return false;
	}
	struct FParsedMotion
	{
		FName RowName;
		FName SocketName;
		UAnimMontage* StartMotion;
		UAnimMontage* LoopMotion;
	};
	TArray<FParsedMotion> Motions;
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
		FParsedMotion Motion;
		Motion.RowName = FName(*Name);
		if (RowNames.Contains(Motion.RowName))
		{
			OutError = FString::Printf(TEXT("Duplicate RowName: %s"), *Name);
			return false;
		}
		RowNames.Add(Motion.RowName);
		if (!TerAttackSheetUtils::ValidateAsset(Folder, Motion.RowName, UTerChargeMotionData::StaticClass(), OutError))
		{
			return false;
		}
		Motion.SocketName = SheetParserUtils::ParseNameValue(Row.FindRef(TEXT("SocketName")));
		Motion.StartMotion = TerAttackSheetUtils::FindMontage(MontageFolder, Row.FindRef(TEXT("StartMotion")), OutError);
		if (!Motion.StartMotion)
		{
			OutError = FString::Printf(TEXT("Row %s StartMotion: %s"), *Name, *OutError);
			return false;
		}
		Motion.LoopMotion = TerAttackSheetUtils::FindMontage(MontageFolder, Row.FindRef(TEXT("LoopMotion")), OutError);
		if (!Motion.LoopMotion)
		{
			OutError = FString::Printf(TEXT("Row %s LoopMotion: %s"), *Name, *OutError);
			return false;
		}
		Motions.Add(Motion);
	}
	TArray<UTerChargeMotionData*> Assets;
	for (const FParsedMotion& Motion : Motions)
	{
		UTerChargeMotionData* Asset = SheetParserUtils::GetOrCreateDataAsset<UTerChargeMotionData>(Folder, TEXT("DA_{0}"), Motion.RowName);
		if (!Asset)
		{
			OutError = FString::Printf(TEXT("Could not create charge motion: %s"), *Motion.RowName.ToString());
			return false;
		}
		Assets.Add(Asset);
	}
	FDataTableEditorUtils::BroadcastPreChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	TargetTable->Modify();
	TargetTable->EmptyTable();
	for (int32 Index = 0; Index < Motions.Num(); ++Index)
	{
		const FParsedMotion& Motion = Motions[Index];
		UTerChargeMotionData* Asset = Assets[Index];
		Asset->Modify();
		Asset->SocketName = Motion.SocketName;
		Asset->StartMotion = Motion.StartMotion;
		Asset->LoopMotion = Motion.LoopMotion;
		Asset->MarkPackageDirty();
		FTerChargeMotionTableRow TableRow;
		TableRow.DataAsset = Asset;
		TargetTable->AddRow(Motion.RowName, TableRow);
	}
	TargetTable->HandleDataTableChanged();
	TargetTable->MarkPackageDirty();
	FDataTableEditorUtils::BroadcastPostChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	OutError.Reset();
	return true;
}
