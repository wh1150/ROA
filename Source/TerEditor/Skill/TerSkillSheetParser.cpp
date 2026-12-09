#include "TerSkillSheetParser.h"

#include "Parser/SheetParserUtils.h"
#include "GameplayEffect.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Texture2D.h"
#include "Skill/TerSkillDefinition.h"
#include "Skill/TerSkillSet.h"

namespace TerSkillSheetParserPrivate
{
	const TCHAR* AssetNameFormat = TEXT("DA_Skill_{0}");
}

UTerSkillSheetParser::UTerSkillSheetParser()
{
	DataAssetDirectory.Path = TEXT("/Game/Ter/UI/Skill/Data");
	IconDirectory.Path = TEXT("/Game/Ter/UI/Skill/Icons");
}

bool UTerSkillSheetParser::OnParseComplete(FString& OutError)
{
	using namespace TerSkillSheetParserPrivate;

	if (!IsValid(TargetSkillSet))
	{
		OutError = TEXT("Target Skill Set must be assigned.");
		return false;
	}
	const FString AssetFolder = SheetParserUtils::TrimCell(DataAssetDirectory.Path);
	if (!FPackageName::IsValidLongPackageName(AssetFolder))
	{
		OutError = TEXT("Data Asset Folder Path must be a valid package path.");
		return false;
	}
	const TArray<FString> SheetHeaders = GetHeaders();
	for (const TCHAR* Header : {TEXT("RowName"), TEXT("SkillTag"), TEXT("DisplayName"), TEXT("Description"),
		TEXT("Price"), TEXT("Effect"), TEXT("Parameters"), TEXT("Icon")})
	{
		if (!SheetHeaders.Contains(Header))
		{
			OutError = FString::Printf(TEXT("Missing required header: %s"), Header);
			return false;
		}
	}

	struct FParsedSkill
	{
		FName RowName;
		FGameplayTag SkillTag;
		FText DisplayName;
		FText Description;
		FText KeyHintText;
		int32 Price = 0;
		TSubclassOf<UGameplayEffect> EffectClass;
		TArray<float> ParameterValues;
		TSoftObjectPtr<UTexture2D> Icon;
	};
	TArray<FParsedSkill> ParsedSkills;
	TSet<FName> RowNames;
	TSet<FGameplayTag> SkillTags;
	// 모든 행을 먼저 검증하여 잘못된 입력으로 기존 에셋을 덮어쓰지 않는다.
	for (int32 RowIndex = 0; RowIndex < GetRowCount(); ++RowIndex)
	{
		TMap<FString, FString> Row;
		if (!GetRowAt(RowIndex, Row))
		{
			OutError = FString::Printf(TEXT("Could not read row %d."), RowIndex + 1);
			return false;
		}
		const FString RowNameString = SheetParserUtils::TrimCell(Row.FindRef(TEXT("RowName")));
		if (SheetParserUtils::IsUnsetValue(RowNameString))
		{
			continue;
		}
		FParsedSkill Skill;
		Skill.RowName = FName(*RowNameString);
		bool bDuplicate = false;
		RowNames.Add(Skill.RowName, &bDuplicate);
		if (bDuplicate)
		{
			OutError = FString::Printf(TEXT("Duplicate RowName: %s"), *RowNameString);
			return false;
		}
		const FString AssetPath = UPathDataLoadHelper::MakeAssetReferencePath(AssetFolder,
			SheetParserUtils::MakeGeneratedAssetName(AssetNameFormat, Skill.RowName));
		const UObject* Existing = LoadObject<UObject>(nullptr, *AssetPath, nullptr, LOAD_NoWarn);
		if (Existing && !Existing->IsA<UTerSkillDefinition>())
		{
			OutError = FString::Printf(TEXT("Row %s: an asset of another class already exists: %s"), *RowNameString, *AssetPath);
			return false;
		}

		const FString TagString = SheetParserUtils::TrimCell(Row.FindRef(TEXT("SkillTag")));
		Skill.SkillTag = FGameplayTag::RequestGameplayTag(FName(*TagString), false);
		bool bDuplicateTag = false;
		SkillTags.Add(Skill.SkillTag, &bDuplicateTag);
		if (!Skill.SkillTag.IsValid() || bDuplicateTag)
		{
			OutError = FString::Printf(TEXT("Row %s: SkillTag '%s' is unknown or used by another row."), *RowNameString, *TagString);
			return false;
		}
		Skill.DisplayName = FText::FromString(SheetParserUtils::TrimCell(Row.FindRef(TEXT("DisplayName"))));
		// 구글 시트 TSV는 셀 안 줄바꿈을 공백으로 보내므로, 시트에 적은 \n을 줄바꿈으로 바꾼다.
		Skill.Description = FText::FromString(SheetParserUtils::TrimCell(Row.FindRef(TEXT("Description"))).Replace(TEXT("\\n"), TEXT("\n")));
		// KeyHintText는 선택 열이다. 열이 없거나 셀이 비면 빈 값이 된다.
		Skill.KeyHintText = FText::FromString(SheetParserUtils::TrimCell(Row.FindRef(TEXT("KeyHintText"))).Replace(TEXT("\\n"), TEXT("\n")));
		const FString IconString = SheetParserUtils::TrimCell(Row.FindRef(TEXT("Icon")));
		if (!SheetParserUtils::IsUnsetValue(IconString))
		{
			// 이름만 적으면 설정 폴더와 조합한다. 전체 경로와 에디터의 참조 복사 형식도 허용한다.
			FString IconPath = FPackageName::ExportTextPathToObjectPath(IconString);
			if (!IconPath.StartsWith(TEXT("/")))
			{
				const FString IconFolder = SheetParserUtils::TrimCell(IconDirectory.Path);
				if (!FPackageName::IsValidLongPackageName(IconFolder))
				{
					OutError = TEXT("Icon Folder Path must be a valid package path.");
					return false;
				}
				IconPath = UPathDataLoadHelper::MakeAssetReferencePath(IconFolder, IconPath);
			}
			else if (FPackageName::IsValidLongPackageName(IconPath))
			{
				IconPath += TEXT(".") + FPackageName::GetShortName(IconPath);
			}
			if (!FPackageName::IsValidObjectPath(IconPath))
			{
				OutError = FString::Printf(TEXT("Row %s: invalid Icon path '%s'."), *RowNameString, *IconString);
				return false;
			}
			const FSoftObjectPath SoftPath(IconPath);
			const FAssetData IconAsset = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"))
				.Get().GetAssetByObjectPath(SoftPath);
			if (!IconAsset.IsValid() || !IconAsset.GetClass() || !IconAsset.GetClass()->IsChildOf(UTexture2D::StaticClass()))
			{
				OutError = FString::Printf(TEXT("Row %s: Icon '%s' must reference a Texture2D asset."), *RowNameString, *IconString);
				return false;
			}
			Skill.Icon = TSoftObjectPtr<UTexture2D>(SoftPath);
		}
		const FString EffectString = SheetParserUtils::TrimCell(Row.FindRef(TEXT("Effect")));
		if (!SheetParserUtils::IsUnsetValue(EffectString))
		{
			// 짧은 이름은 TerGame의 네이티브 클래스로 해석하고, 전체 클래스 경로도 허용한다.
			const FString ClassPath = EffectString.StartsWith(TEXT("/"))
				? EffectString : TEXT("/Script/TerGame.") + EffectString;
			Skill.EffectClass = LoadClass<UGameplayEffect>(nullptr, *ClassPath, nullptr, LOAD_NoWarn);
			if (!Skill.EffectClass)
			{
				OutError = FString::Printf(TEXT("Row %s: GameplayEffect class '%s' was not found."), *RowNameString, *EffectString);
				return false;
			}
		}

		const FString ParametersString = SheetParserUtils::TrimCell(Row.FindRef(TEXT("Parameters")));
		if (!SheetParserUtils::IsUnsetValue(ParametersString))
		{
			TArray<FString> Parameters;
			ParametersString.ParseIntoArray(Parameters, TEXT(","), false);
			for (FString Parameter : Parameters)
			{
				Parameter.TrimStartAndEndInline();
				// %는 표시용이다. 20%를 0.2로 환산하지 않고 숫자 20으로 전달한다.
				Parameter.RemoveFromEnd(TEXT("%"));
				Parameter.TrimStartAndEndInline();
				bool bHasDigit = false;
				for (const TCHAR Character : Parameter)
				{
					bHasDigit |= FChar::IsDigit(Character);
				}
				float Value = 0.0f;
				if (!bHasDigit || !Parameter.IsNumeric() || !LexTryParseString(Value, *Parameter) || !FMath::IsFinite(Value))
				{
					OutError = FString::Printf(TEXT("Row %s: invalid parameter '%s'. Use numbers with an optional trailing %% separated by commas."),
						*RowNameString, *Parameter);
					return false;
				}
				Skill.ParameterValues.Add(Value);
			}
		}

		const FString PriceString = SheetParserUtils::TrimCell(Row.FindRef(TEXT("Price")));
		if (!SheetParserUtils::IsUnsetValue(PriceString) && (!LexTryParseString(Skill.Price, *PriceString) || Skill.Price < 0))
		{
			OutError = FString::Printf(TEXT("Row %s: invalid Price '%s'."), *RowNameString, *PriceString);
			return false;
		}
		// 미구현 행은 Effect를 비워 둘 수 있지만, 설명에 쓰는 인덱스와 입력 수치는 검증한다.
		FString ValidationError;
		if (!UTerSkillDefinition::ValidateDescription(Skill.Description, Skill.ParameterValues.Num(), ValidationError))
		{
			OutError = FString::Printf(TEXT("Row %s: %s"), *RowNameString, *ValidationError);
			return false;
		}
		if (Skill.EffectClass)
		{
			UTerSkillDefinition* Preview = NewObject<UTerSkillDefinition>();
			Preview->SkillTag = Skill.SkillTag;
			Preview->Description = Skill.Description;
			Preview->Price = Skill.Price;
			Preview->EffectClass = Skill.EffectClass;
			Preview->ParameterValues = Skill.ParameterValues;
			if (!Preview->ValidateDefinition(ValidationError))
			{
				OutError = FString::Printf(TEXT("Row %s: %s"), *RowNameString, *ValidationError);
				return false;
			}
		}
		ParsedSkills.Add(MoveTemp(Skill));
	}
	if (ParsedSkills.IsEmpty())
	{
		OutError = TEXT("No skill rows found.");
		return false;
	}

	TArray<UTerSkillDefinition*> Definitions;
	for (const FParsedSkill& Skill : ParsedSkills)
	{
		UTerSkillDefinition* Definition = SheetParserUtils::GetOrCreateDataAsset<UTerSkillDefinition>(
			AssetFolder, AssetNameFormat, Skill.RowName);
		if (!Definition)
		{
			OutError = FString::Printf(TEXT("Could not create skill asset for row %s."), *Skill.RowName.ToString());
			return false;
		}
		Definitions.Add(Definition);
	}
	for (int32 Index = 0; Index < ParsedSkills.Num(); ++Index)
	{
		const FParsedSkill& Skill = ParsedSkills[Index];
		UTerSkillDefinition* Definition = Definitions[Index];
		Definition->Modify();
		Definition->SkillTag = Skill.SkillTag;
		Definition->DisplayName = Skill.DisplayName;
		Definition->Description = Skill.Description;
		Definition->KeyHintText = Skill.KeyHintText;
		Definition->Price = Skill.Price;
		// 빈 셀도 반영하여 Effect와 파라미터의 기준을 시트로 통일한다.
		Definition->EffectClass = Skill.EffectClass;
		Definition->ParameterValues = Skill.ParameterValues;
		Definition->Icon = Skill.Icon;
		Definition->MarkPackageDirty();
	}
	TargetSkillSet->Modify();
	TargetSkillSet->Skills.Reset();
	TargetSkillSet->Skills.Append(Definitions);
	TargetSkillSet->MarkPackageDirty();
	OutError.Reset();
	return true;
}
