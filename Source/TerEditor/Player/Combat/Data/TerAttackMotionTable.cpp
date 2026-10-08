#include "TerAttackMotionTable.h"

#include "Animation/AnimMontage.h"
#include "DataTableEditorUtils.h"
#include "Engine/DataTable.h"
#include "Parser/SheetParserUtils.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Combat/Data/TerAttackMotionPreset.h"
#include "Player/Combat/Data/TerAttackMotionTableRow.h"
#include "String/LexFromString.h"

UTerAttackMotionTable::UTerAttackMotionTable()
{
	DataAssetDirectory.Path = TEXT("/Game/Ter/Player/Data/AttackMotions");
	MontageDirectory.Path = TEXT("/Game/Ter/Player/TestAnims");
}

void UTerAttackMotionTable::PostLoad()
{
	Super::PostLoad();
	if (!DataAssetFolderPath.IsEmpty())
	{
		DataAssetDirectory.Path = DataAssetFolderPath;
		DataAssetFolderPath.Reset();
	}
	if (!MontageFolderPath.IsEmpty())
	{
		MontageDirectory.Path = MontageFolderPath;
		MontageFolderPath.Reset();
	}
}

bool UTerAttackMotionTable::OnParseComplete(FString& OutError)
{
	if (!IsValid(TargetTable) || TargetTable->GetRowStruct() != FTerAttackMotionTableRow::StaticStruct())
	{
		OutError = TEXT("Target Table must be assigned and use FTerAttackMotionTableRow.");
		return false;
	}
	const FString AssetFolder = SheetParserUtils::TrimCell(DataAssetDirectory.Path);
	const FString MontageFolder = SheetParserUtils::TrimCell(MontageDirectory.Path);
	if (!FPackageName::IsValidLongPackageName(AssetFolder) ||
		!FPackageName::IsValidLongPackageName(MontageFolder))
	{
		OutError = TEXT("Data Asset Folder Path and Montage Folder Path must be valid package paths.");
		return false;
	}
	const TArray<FString> RequiredHeaders = {
		TEXT("RowName"), TEXT("DisplayName"), TEXT("Description"), TEXT("DamageMultiplier"),
		TEXT("PoiseMultiplier"), TEXT("PoiseDamage"), TEXT("AttackTag"), TEXT("Montage"),
		TEXT("AttackType"), TEXT("AttackIndex"), TEXT("SocketName")
	};
	const TArray<FString> SheetHeaders = GetHeaders();
	for (const FString& Header : RequiredHeaders)
	{
		if (!SheetHeaders.Contains(Header))
		{
			OutError = FString::Printf(TEXT("Missing required header: %s"), *Header);
			return false;
		}
	}

	struct FParsedMotion
	{
		FName RowName;
		FText DisplayName;
		FText Description;
		float DamageMultiplier = 1.0f;
		float PoiseMultiplier = 1.0f;
		float PoiseDamage = 0.0f;
		FGameplayTag AttackTag;
		UAnimMontage* Montage = nullptr;
		ETerAttackType AttackType = ETerAttackType::Weak;
		int32 AttackIndex = 1;
		FName SocketName;
	};
	TArray<FParsedMotion> ParsedMotions;
	TSet<FName> RowNames;
	for (int32 RowIndex = 0; RowIndex < GetRowCount(); ++RowIndex)
	{
		TMap<FString, FString> RowData;
		if (!GetRowAt(RowIndex, RowData))
		{
			OutError = FString::Printf(TEXT("Could not read row %d."), RowIndex + 1);
			return false;
		}
		const FString RowNameString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("RowName")));
		if (SheetParserUtils::IsUnsetValue(RowNameString))
		{
			continue;
		}
		FParsedMotion Motion;
		Motion.RowName = FName(*RowNameString);
		if (RowNames.Contains(Motion.RowName))
		{
			OutError = FString::Printf(TEXT("Duplicate RowName: %s"), *RowNameString);
			return false;
		}
		RowNames.Add(Motion.RowName);
		const FString AssetName = SheetParserUtils::MakeGeneratedAssetName(TEXT("DA_{0}"), Motion.RowName);
		if (!FPackageName::IsValidLongPackageName(UPathDataLoadHelper::MakePackagePath(AssetFolder, AssetName)))
		{
			OutError = FString::Printf(TEXT("Invalid asset name in row %s."), *RowNameString);
			return false;
		}
		const FString AssetPath = UPathDataLoadHelper::MakeAssetReferencePath(AssetFolder, AssetName);
		const UObject* ExistingAsset = LoadObject<UObject>(nullptr, *AssetPath, {}, LOAD_NoWarn);
		if (ExistingAsset && !ExistingAsset->IsA<UTerAttackMotionData>())
		{
			OutError = FString::Printf(TEXT("An asset of another class already exists: %s"), *AssetPath);
			return false;
		}
		Motion.DisplayName = FText::FromString(SheetParserUtils::TrimCell(RowData.FindRef(TEXT("DisplayName"))));
		Motion.Description = FText::FromString(SheetParserUtils::TrimCell(RowData.FindRef(TEXT("Description"))));
		const FString AttackTagString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("AttackTag")));
		Motion.AttackTag = FGameplayTag::RequestGameplayTag(FName(*AttackTagString), false);
		if (!Motion.AttackTag.IsValid())
		{
			OutError = FString::Printf(TEXT("Invalid AttackTag in row %s: %s"), *RowNameString, *AttackTagString);
			return false;
		}
		const FString DamageString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("DamageMultiplier")));
		const FString PoiseMultiplierString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("PoiseMultiplier")));
		const FString PoiseString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("PoiseDamage")));
		if (!LexTryParseString(Motion.DamageMultiplier, *DamageString) ||
			!FMath::IsFinite(Motion.DamageMultiplier) || Motion.DamageMultiplier < 0.0f)
		{
			OutError = FString::Printf(TEXT("Invalid DamageMultiplier in row %s: %s"), *RowNameString, *DamageString);
			return false;
		}
		if (!LexTryParseString(Motion.PoiseMultiplier, *PoiseMultiplierString) ||
			!FMath::IsFinite(Motion.PoiseMultiplier) || Motion.PoiseMultiplier < 0.0f)
		{
			OutError = FString::Printf(TEXT("Invalid PoiseMultiplier in row %s: %s"), *RowNameString, *PoiseMultiplierString);
			return false;
		}
		if (!LexTryParseString(Motion.PoiseDamage, *PoiseString) ||
			!FMath::IsFinite(Motion.PoiseDamage) || Motion.PoiseDamage < 0.0f)
		{
			OutError = FString::Printf(TEXT("Invalid PoiseDamage in row %s: %s"), *RowNameString, *PoiseString);
			return false;
		}
		const FString AttackTypeString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("AttackType")));
		if (AttackTypeString == TEXT("Weak"))
		{
			Motion.AttackType = ETerAttackType::Weak;
		}
		else if (AttackTypeString == TEXT("Strong"))
		{
			Motion.AttackType = ETerAttackType::Strong;
		}
		else if (AttackTypeString == TEXT("Burst"))
		{
			Motion.AttackType = ETerAttackType::Burst;
		}
		else
		{
			OutError = FString::Printf(TEXT("Invalid AttackType in row %s: %s. Expected Weak, Strong or Burst."),
				*RowNameString, *AttackTypeString);
			return false;
		}
		const FString AttackIndexString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("AttackIndex")));
		if (!LexTryParseString(Motion.AttackIndex, *AttackIndexString) || Motion.AttackIndex < 1)
		{
			OutError = FString::Printf(TEXT("Invalid AttackIndex in row %s: %s. Expected a positive integer."),
				*RowNameString, *AttackIndexString);
			return false;
		}
		Motion.SocketName = SheetParserUtils::ParseNameValue(RowData.FindRef(TEXT("SocketName")));
		const FString MontageString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("Montage")));
		if (!SheetParserUtils::IsUnsetValue(MontageString))
		{
			FString MontagePath = MontageString;
			if (!MontagePath.StartsWith(TEXT("/")))
			{
				MontagePath = UPathDataLoadHelper::MakeAssetReferencePath(MontageFolder, MontageString);
			}
			else if (!MontagePath.Contains(TEXT(".")))
			{
				MontagePath += TEXT(".") + FPackageName::GetLongPackageAssetName(MontageString);
			}
			Motion.Montage = LoadObject<UAnimMontage>(nullptr, *MontagePath);
			if (!Motion.Montage)
			{
				OutError = FString::Printf(TEXT("Montage not found in row %s: %s"), *RowNameString, *MontagePath);
				return false;
			}
		}
		ParsedMotions.Add(MoveTemp(Motion));
	}
	if (ParsedMotions.IsEmpty())
	{
		OutError = TEXT("No attack rows found.");
		return false;
	}

	TArray<UTerAttackMotionData*> MotionAssets;
	for (const FParsedMotion& Motion : ParsedMotions)
	{
		UTerAttackMotionData* Asset = SheetParserUtils::GetOrCreateDataAsset<UTerAttackMotionData>(
			AssetFolder, TEXT("DA_{0}"), Motion.RowName);
		if (!Asset)
		{
			OutError = FString::Printf(TEXT("Could not create attack asset for row %s."), *Motion.RowName.ToString());
			return false;
		}
		MotionAssets.Add(Asset);
	}

	FDataTableEditorUtils::BroadcastPreChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	TargetTable->Modify();
	TargetTable->EmptyTable();
	for (int32 Index = 0; Index < ParsedMotions.Num(); ++Index)
	{
		const FParsedMotion& Motion = ParsedMotions[Index];
		UTerAttackMotionData* Asset = MotionAssets[Index];
		Asset->Modify();
		Asset->Name = Motion.DisplayName;
		Asset->Description = Motion.Description;
		Asset->DamageMultiplier = Motion.DamageMultiplier;
		Asset->PoiseMultiplier = Motion.PoiseMultiplier;
		Asset->PoiseDamage = Motion.PoiseDamage;
		Asset->AttackTag = Motion.AttackTag;
		Asset->Montage = Motion.Montage;
		Asset->AttackType = Motion.AttackType;
		Asset->AttackIndex = Motion.AttackIndex;
		Asset->ActionSocketName = Motion.SocketName;
		Asset->MarkPackageDirty();
		FTerAttackMotionTableRow TableRow;
		TableRow.DisplayName = Motion.DisplayName;
		TableRow.DataAsset = Asset;
		TargetTable->AddRow(Motion.RowName, TableRow);
	}
	TargetTable->HandleDataTableChanged();
	TargetTable->MarkPackageDirty();
	FDataTableEditorUtils::BroadcastPostChange(TargetTable, FDataTableEditorUtils::EDataTableChangeInfo::RowList);
	OutError.Reset();
	return true;
}
