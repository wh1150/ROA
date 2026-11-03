#include "TerAttackMotionTable.h"
#include "TerAttackSheetUtils.h"

#include "Animation/AnimMontage.h"
#include "Combat/Data/TerCombatReactionTypes.h"
#include "DataTableEditorUtils.h"
#include "Engine/DataTable.h"
#include "Parser/SheetParserUtils.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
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
		TEXT("PoiseMultiplier"), TEXT("PoiseDamageMultiplier"), TEXT("ReactionStage"), TEXT("AttackTag"), TEXT("Montage"),
		TEXT("AttackType"), TEXT("ActionSocketName"), TEXT("BurstType")
	};
	if (!TerAttackSheetUtils::ValidateHeaders(GetHeaders(), RequiredHeaders, OutError))
	{
		return false;
	}

	struct FParsedMotion
	{
		FName RowName;
		FText DisplayName;
		FText Description;
		float DamageMultiplier = 1.0f;
		float PoiseMultiplier = 1.0f;
		float PoiseDamageMultiplier = 0.0f;
		FGameplayTag AttackTag;
		FGameplayTag ReactionStage;
		UAnimMontage* Montage = nullptr;
		ETerAttackType AttackType = ETerAttackType::Weak;
		ETerBurstType BurstType = ETerBurstType::Normal;
		FName ActionSocketName;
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
		if (!TerAttackSheetUtils::ValidateAsset(AssetFolder, Motion.RowName, UTerAttackMotionData::StaticClass(), OutError))
		{
			return false;
		}
		Motion.DisplayName = FText::FromString(SheetParserUtils::TrimCell(RowData.FindRef(TEXT("DisplayName"))));
		Motion.Description = FText::FromString(SheetParserUtils::TrimCell(RowData.FindRef(TEXT("Description"))));
		FString ReactionStageString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("ReactionStage")));
		if (ReactionStageString.IsEmpty())
		{
			ReactionStageString = TEXT("Light");
		}
		else if (ReactionStageString == TEXT("Middle"))
		{
			ReactionStageString = TEXT("Medium");
		}
		if (!ReactionStageString.StartsWith(TEXT("Ter.Combat.Reaction.")))
		{
			ReactionStageString = TEXT("Ter.Combat.Reaction.") + ReactionStageString;
		}
		ReactionStageString = ReactionStageString.Replace(TEXT("Ter.Combat.Reaction.Heavy"), TEXT("Ter.Combat.Reaction.Falldown"));
		Motion.ReactionStage = FGameplayTag::RequestGameplayTag(FName(*ReactionStageString), false);
		if (!TerCombatReactionStages::FindDefinition(Motion.ReactionStage))
		{
			OutError = FString::Printf(TEXT("Invalid ReactionStage in row %s: %s. Expected None, Light, Middle, Medium, Large or Falldown."),
				*RowNameString, *RowData.FindRef(TEXT("ReactionStage")));
			return false;
		}
		const FString AttackTagString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("AttackTag")));
		Motion.AttackTag = FGameplayTag::RequestGameplayTag(FName(*AttackTagString), false);
		if (!Motion.AttackTag.IsValid())
		{
			OutError = FString::Printf(TEXT("Invalid AttackTag in row %s: %s"), *RowNameString, *AttackTagString);
			return false;
		}
		const FString DamageString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("DamageMultiplier")));
		const FString PoiseMultiplierString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("PoiseMultiplier")));
		const FString PoiseDamageMultiplierString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("PoiseDamageMultiplier")));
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
		if (!LexTryParseString(Motion.PoiseDamageMultiplier, *PoiseDamageMultiplierString) ||
			!FMath::IsFinite(Motion.PoiseDamageMultiplier) || Motion.PoiseDamageMultiplier < 0.0f)
		{
			OutError = FString::Printf(TEXT("Invalid PoiseDamageMultiplier in row %s: %s"), *RowNameString, *PoiseDamageMultiplierString);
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
		const FString BurstTypeString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("BurstType")));
		if (SheetParserUtils::IsUnsetValue(BurstTypeString) || BurstTypeString == TEXT("Normal"))
		{
			Motion.BurstType = ETerBurstType::Normal;
		}
		else if (BurstTypeString == TEXT("FollowUp"))
		{
			Motion.BurstType = ETerBurstType::FollowUp;
		}
		else if (BurstTypeString == TEXT("Charge"))
		{
			Motion.BurstType = ETerBurstType::Charge;
		}
		else
		{
			OutError = FString::Printf(TEXT("Invalid BurstType in row %s: %s. Expected Normal, FollowUp or Charge."),
				*RowNameString, *BurstTypeString);
			return false;
		}
		Motion.ActionSocketName = SheetParserUtils::ParseNameValue(RowData.FindRef(TEXT("ActionSocketName")));
		const FString MontageString = SheetParserUtils::TrimCell(RowData.FindRef(TEXT("Montage")));
		if (!SheetParserUtils::IsUnsetValue(MontageString))
		{
			Motion.Montage = TerAttackSheetUtils::FindMontage(MontageFolder, MontageString, OutError);
			if (!Motion.Montage)
			{
				OutError = FString::Printf(TEXT("Row %s: %s"), *RowNameString, *OutError);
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
		Asset->DamageSettings.DamageMultiplier = Motion.DamageMultiplier;
		Asset->PoiseMultiplier = Motion.PoiseMultiplier;
		Asset->DamageSettings.PoiseDamageMultiplier = Motion.PoiseDamageMultiplier;
		Asset->DamageSettings.ReactionStage = Motion.ReactionStage;
		Asset->AttackTag = Motion.AttackTag;
		Asset->Montage = Motion.Montage;
		Asset->AttackType = Motion.AttackType;
		Asset->BurstType = Motion.BurstType;
		if (Motion.BurstType != ETerBurstType::Charge)
		{
			Asset->ChargeData = nullptr;
		}
		if (Motion.BurstType != ETerBurstType::FollowUp)
		{
			Asset->FollowUpData = nullptr;
		}
		Asset->ActionSocketName = Motion.ActionSocketName;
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
