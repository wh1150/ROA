#include "TerBossBalanceDataParser.h"
#include "Combat/Data/TerCombatReactionTypes.h"
#include "Combat/TerCombatGameplayTags.h"

#include "Boss/Data/TerBossBalanceData.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossArmorComponent.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/Ability/TerBossAttackAbility.h"
#include "Engine/Blueprint.h"
#include "Editor.h"
#include "ScopedTransaction.h"
#include "Parser/SheetValidation.h"
#include "Parser/SheetDataTableUtils.h"
#include "UObject/UnrealType.h"
#include <type_traits>

namespace TerBossBalanceDataParserPrivate
{
	void PropagateArmorBalance(UBossArmorComponent* Template,
		const TArray<FBossArmorEntryDefinition>& PreviousEntries, const TSet<FName>& UpdatedEntries)
	{
		TArray<UObject*> Instances;
		CastChecked<ABossBaseCharacter>(Template->GetOwner())->GetArchetypeInstances(Instances);
		for (UObject* Object : Instances)
		{
			ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(Object);
			UBossArmorComponent* Instance = Boss ? Boss->Armor.Get() : nullptr;
			if (!IsValid(Instance) || Instance->GetClass()->HasAnyClassFlags(CLASS_NewerVersionExists)
				|| Instance->GetOutermost()->HasAnyPackageFlags(PKG_PlayInEditor)) { continue; }
			bool bChanged = false;
			const auto UpdateInheritedValue = [Instance, &bChanged](float& Value, float Previous, float Updated)
			{
				if (Value == Previous && Value != Updated)
				{
					if (!bChanged) { Instance->GetOwner()->Modify(); Instance->Modify(); }
					Value = Updated;
					bChanged = true;
				}
			};
			for (FBossArmorEntryDefinition& Entry : Instance->ArmorEntries)
			{
				if (!UpdatedEntries.Contains(Entry.EntryId)) { continue; }
				const auto MatchesId = [&Entry](const FBossArmorEntryDefinition& Item) { return Item.EntryId == Entry.EntryId; };
				const FBossArmorEntryDefinition* Previous = PreviousEntries.FindByPredicate(MatchesId);
				const FBossArmorEntryDefinition* Updated = Template->ArmorEntries.FindByPredicate(MatchesId);
				if (!Previous || !Updated) { continue; }
				UpdateInheritedValue(Entry.MaxArmor, Previous->MaxArmor, Updated->MaxArmor);
				UpdateInheritedValue(Entry.MaxDamageReduction, Previous->MaxDamageReduction, Updated->MaxDamageReduction);
				UpdateInheritedValue(Entry.DestroyedDamageMultiplier, Previous->DestroyedDamageMultiplier, Updated->DestroyedDamageMultiplier);
			}
			if (bChanged) { Instance->PostEditChange(); Instance->MarkPackageDirty(); }
		}
	}

	// 숫자/정수/bool/Gameplay Tag를 검증한다. SheetOptional로 지정한 신규 열만 생략 가능하다.
	// ExistingTable을 주면 생략한 열은 같은 행의 기존 DT 값을 유지한다.
	template<typename TRow>
	bool ParseRows(const TArray<FString>& Headers, const TArray<TMap<FString, FString>>& Rows,
		TMap<FName, TRow>& OutRows, FString& OutError, const TCHAR* ParserName = TEXT("BossBalance"),
		const UDataTable* ExistingTable = nullptr)
	{
		using namespace SheetValidation;
		FParseReport Report;
		if (GEditor && GEditor->PlayWorld)
		{
			OutError = TEXT("PIE를 종료한 뒤 밸런스를 로드하세요.");
			return false;
		}
		TArray<FString> RequiredHeaders { TEXT("RowName") };
		for (TFieldIterator<FProperty> It(TRow::StaticStruct(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
		{
			if (!It->HasMetaData(TEXT("SheetOptional"))) { RequiredHeaders.Add(It->GetName()); }
		}
		ValidateRequiredHeaders(Headers, RequiredHeaders, &Report);
		if (Rows.IsEmpty())
		{
			Report.AddIssue(EParseIssueSeverity::Error, TEXT("데이터 행이 없습니다."));
		}
		if (Report.HasErrors()) { return FinalizeParseReport(ParserName, Report, OutError); }

		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			const int32 PreviousErrors = Report.ErrorCount;
			FSheetRowReader Reader(Rows[Index], Index, Report);
			const FName Name = Reader.GetRequiredName(TEXT("RowName"));
			if (OutRows.Contains(Name))
			{
				Report.AddIssue(EParseIssueSeverity::Error, TEXT("RowName이 중복되었습니다."), Index, Name);
			}
			const TRow* ExistingRow = ExistingTable ? ExistingTable->FindRow<TRow>(Name, ParserName, false) : nullptr;
			TRow& Row = OutRows.Add(Name, ExistingRow ? *ExistingRow : TRow());
			for (TFieldIterator<FProperty> It(TRow::StaticStruct(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				FProperty* Property = *It;
				const FString Column = Property->GetName();
				if (Property->HasMetaData(TEXT("SheetOptional")) && !Headers.Contains(Column)) { continue; }
				const FString* RawCell = Rows[Index].Find(Column);
				// 태그의 None은 빈 셀이 아니라 명시적인 제거 값이다.
				const bool bClearTag = Column == TEXT("CategoryTag") && RawCell
					&& RawCell->TrimStartAndEnd().Equals(TEXT("None"), ESearchCase::IgnoreCase);
				const bool bDefaultReactionStage = Column == TEXT("ReactionStage") && RawCell && RawCell->TrimStartAndEnd().IsEmpty();
				const bool bNoneReactionStage = Column == TEXT("ReactionStage") && RawCell
					&& RawCell->TrimStartAndEnd().Equals(TEXT("None"), ESearchCase::IgnoreCase);
				const FString Cell = bNoneReactionStage ? TerCombatGameplayTags::Reaction_None.GetTag().ToString()
					: (bDefaultReactionStage ? FString() : (bClearTag ? TEXT("None") : Reader.GetRequiredString(Column)));
				void* Address = Property->ContainerPtrToValuePtr<void>(&Row);
				double Value = 0.0;
				bool bValid = false;
				if (FStructProperty* Struct = CastField<FStructProperty>(Property); Struct && Struct->Struct == FGameplayTag::StaticStruct())
				{
					const FName TagName(*Cell);
					const FGameplayTag Tag = TagName.IsNone() ? FGameplayTag() : FGameplayTag::RequestGameplayTag(TagName, false);
					bValid = TagName.IsNone() || Tag.IsValid();
					if (Column == TEXT("ReactionStage") && Tag.IsValid())
					{
						bValid = TerCombatReactionStages::FindDefinition(Tag) != nullptr;
					}
					*static_cast<FGameplayTag*>(Address) = Tag;
					if (!bValid)
					{
						Report.AddIssue(EParseIssueSeverity::Error, TEXT("등록되지 않은 Gameplay Tag입니다."), Index, Name, Column, Cell);
						continue;
					}
				}
				else if (FNameProperty* NameProperty = CastField<FNameProperty>(Property))
				{
					const FName NameValue(*Cell);
					bValid = !NameValue.IsNone();
					NameProperty->SetPropertyValue(Address, NameValue);
				}
				else if (FFloatProperty* Float = CastField<FFloatProperty>(Property))
				{
					float Number = 0.0f;
					bValid = Cell.IsNumeric() && LexTryParseString(Number, *Cell) && FMath::IsFinite(Number);
					Value = Number;
					Float->SetPropertyValue(Address, Number);
				}
				else if (FIntProperty* Integer = CastField<FIntProperty>(Property))
				{
					int32 Number = 0;
					bValid = !Cell.IsEmpty();
					for (TCHAR Ch : Cell) { bValid &= FChar::IsDigit(Ch); }
					bValid &= LexTryParseString(Number, *Cell);
					Value = Number;
					Integer->SetPropertyValue(Address, Number);
				}
				else if (FBoolProperty* Boolean = CastField<FBoolProperty>(Property))
				{
					bValid = Cell.Equals(TEXT("true"), ESearchCase::IgnoreCase) || Cell.Equals(TEXT("false"), ESearchCase::IgnoreCase)
						|| Cell == TEXT("0") || Cell == TEXT("1");
					Boolean->SetPropertyValue(Address, Cell.Equals(TEXT("true"), ESearchCase::IgnoreCase) || Cell == TEXT("1"));
				}
				if (Property->HasMetaData(TEXT("ClampMin"))) { bValid &= Value >= FCString::Atod(*Property->GetMetaData(TEXT("ClampMin"))); }
				if (Property->HasMetaData(TEXT("ClampMax"))) { bValid &= Value <= FCString::Atod(*Property->GetMetaData(TEXT("ClampMax"))); }
				if (!bValid)
				{
					Report.AddIssue(EParseIssueSeverity::Error, TEXT("값의 타입 또는 허용 범위가 잘못되었습니다."), Index, Name, Column, Cell);
				}
			}
			if constexpr (std::is_same_v<TRow, FBossPatternBalanceTableRow>)
			{
				if (Row.IdealMinDistance > Row.IdealMaxDistance || Row.HardMinDistance > Row.HardMaxDistance)
				{
					Report.AddIssue(EParseIssueSeverity::Error, TEXT("최소 거리가 최대 거리보다 큽니다."), Index, Name);
				}
			}
			if (Report.ErrorCount == PreviousErrors) { Report.AddSuccess(); }
		}
		return FinalizeParseReport(ParserName, Report, OutError);
	}
}

bool UBossBalanceDataParser::OnParseComplete(FString& OutError)
{
	using namespace SheetDataTableUtils;
	if (!ValidateTargetTable(TEXT("BossBalance"), TargetTable, FBossBalanceTableRow::StaticStruct(), OutError)) { return false; }
	TMap<FName, FBossBalanceTableRow> Rows;
	if (!TerBossBalanceDataParserPrivate::ParseRows(GetHeaders(), ParsedRows, Rows, OutError, TEXT("BossBalance"), TargetTable))
	{
		return false;
	}
	// 모든 행 검증이 성공한 뒤에만 수정한다. 에디터 Undo로 되돌릴 수 있다.
	const FScopedTransaction Transaction(NSLOCTEXT("Ter", "ImportBossBalance", "Import Boss Balance"));
	FScopedDataTableEditNotification TableEdit(TargetTable);
	for (const auto& Entry : Rows)
	{
		TargetTable->AddRow(Entry.Key, Entry.Value);
	}
	return true;
}

bool UBossArmorBalanceDataParser::OnParseComplete(FString& OutError)
{
	using namespace SheetDataTableUtils;
	if (!ValidateTargetTable(TEXT("BossArmorBalance"), TargetTable, FBossArmorBalanceTableRow::StaticStruct(), OutError)) { return false; }
	TMap<FName, FBossArmorBalanceTableRow> Rows;
	if (!TerBossBalanceDataParserPrivate::ParseRows(GetHeaders(), ParsedRows, Rows, OutError, TEXT("BossArmorBalance"))) { return false; }
	TMap<FName, UBossArmorComponent*> Targets;
	TSet<const UClass*> BossClasses;
	for (const auto& Target : TargetBosses)
	{
		const UClass* Class = Target.Value.Get();
		const UBlueprint* Blueprint = Class ? Cast<UBlueprint>(Class->ClassGeneratedBy) : nullptr;
		const ABossBaseCharacter* Boss = Class ? Cast<ABossBaseCharacter>(Class->GetDefaultObject()) : nullptr;
		if (Target.Key.IsNone() || !IsValid(Blueprint) || Blueprint->HasAnyFlags(RF_Transient)
			|| Blueprint->GetPackage() == GetTransientPackage() || !Boss || !IsValid(Boss->Armor) || BossClasses.Contains(Class))
		{
			OutError = TEXT("TargetBosses에 고유한 BossID와 서로 다른 저장 가능한 보스 Blueprint를 연결하세요.");
			return false;
		}
		BossClasses.Add(Class);
		Targets.Add(Target.Key, Boss->Armor);
	}
	TMap<FName, TSet<FName>> SeenEntries;
	for (const auto& Pair : Rows)
	{
		const FBossArmorBalanceTableRow& Row = Pair.Value;
		UBossArmorComponent* const* Target = Targets.Find(Row.BossID);
		if (!Target || SeenEntries.FindOrAdd(Row.BossID).Contains(Row.EntryId))
		{
			OutError = FString::Printf(TEXT("연결되지 않은 BossID 또는 중복된 방어구 ID입니다: %s / %s"), *Row.BossID.ToString(), *Row.EntryId.ToString());
			return false;
		}
		SeenEntries.FindOrAdd(Row.BossID).Add(Row.EntryId);
		const int32 MatchCount = (*Target)->ArmorEntries.FilterByPredicate([&Row](const FBossArmorEntryDefinition& Entry)
		{
			return Entry.EntryId == Row.EntryId;
		}).Num();
		if (MatchCount != 1)
		{
			OutError = FString::Printf(TEXT("BP ArmorEntries에서 EntryId가 없거나 중복됩니다: %s / %s"), *Row.BossID.ToString(), *Row.EntryId.ToString());
			return false;
		}
	}
	// 모든 행과 BP 연결 검증 후 DT와 컴포넌트를 함께 변경한다. 미기재 부위는 보존한다.
	const FScopedTransaction Transaction(NSLOCTEXT("Ter", "ImportBossArmorBalance", "Import Boss Armor Balance"));
	FScopedDataTableEditNotification TableEdit(TargetTable);
	for (const auto& Target : Targets)
	{
		if (!SeenEntries.Contains(Target.Key)) { continue; }
		const TArray<FBossArmorEntryDefinition> PreviousEntries = Target.Value->ArmorEntries;
		UBlueprint* Blueprint = CastChecked<UBlueprint>(TargetBosses[Target.Key]->ClassGeneratedBy);
		Blueprint->Modify();
		Target.Value->Modify();
		for (const auto& Pair : Rows)
		{
			const FBossArmorBalanceTableRow& Row = Pair.Value;
			if (Row.BossID != Target.Key) { continue; }
			FBossArmorEntryDefinition* Entry = Target.Value->ArmorEntries.FindByPredicate([&Row](const FBossArmorEntryDefinition& Item)
			{
				return Item.EntryId == Row.EntryId;
			});
			Entry->MaxArmor = Row.MaxArmor;
			Entry->MaxDamageReduction = Row.MaxDamageReduction;
			Entry->DestroyedDamageMultiplier = Row.DestroyedDamageMultiplier;
		}
		TerBossBalanceDataParserPrivate::PropagateArmorBalance(Target.Value, PreviousEntries, SeenEntries[Target.Key]);
		Target.Value->PostEditChange();
		Blueprint->MarkPackageDirty();
	}
	for (const auto& Pair : Rows) { TargetTable->AddRow(Pair.Key, Pair.Value); }
	return true;
}

bool UBossPatternBalanceDataParser::OnParseComplete(FString& OutError)
{
	using namespace SheetDataTableUtils;
	if (!GetHeaders().Contains(TEXT("Damage")) || !GetHeaders().Contains(TEXT("PoiseDamage")))
	{
		OutError = TEXT("Damage 또는 PoiseDamage 열이 없습니다. 헤더 이름과 Google Sheet 범위의 끝 열을 확인하세요.");
		return false;
	}
	if (!ValidateTargetTable(TEXT("BossPatternBalance"), TargetTable, FBossPatternBalanceTableRow::StaticStruct(), OutError)) { return false; }
	TMap<FName, FBossPatternBalanceTableRow> Rows;
	if (!TerBossBalanceDataParserPrivate::ParseRows(GetHeaders(), ParsedRows, Rows, OutError)) { return false; }
	TSet<FName> PatternIDs;
	const bool bImportTrackingSpeed = GetHeaders().Contains(TEXT("TrackingTurnSpeed"));
	const bool bImportTrackingAngle = GetHeaders().Contains(TEXT("TrackingMaxAngle"));
	const bool bImportChasingSpeed = GetHeaders().Contains(TEXT("ChasingSpeed"));
	const bool bImportChasingStop = GetHeaders().Contains(TEXT("ChasingStopDistance"));
	const bool bImportChasingMax = GetHeaders().Contains(TEXT("ChasingMaxDistance"));
	const bool bImportChasingRootScale = GetHeaders().Contains(TEXT("ChasingMaxRootScale"));
	const bool bImportEveryWindow = GetHeaders().Contains(TEXT("WindupApproachEveryWindow"));
	const bool bImportHyperArmor = GetHeaders().Contains(TEXT("HyperArmorMultiplier"));
	const bool bImportAbility = bImportTrackingSpeed || bImportTrackingAngle || bImportChasingSpeed || bImportChasingStop || bImportChasingMax
		|| bImportChasingRootScale || bImportEveryWindow || bImportHyperArmor;
	for (const UBossPatternData* Pattern : TargetPatterns)
	{
		if (!IsValid(Pattern) || Pattern->GetPackage() == GetTransientPackage()
			|| Pattern->GetPackage()->HasAnyPackageFlags(PKG_CompiledIn) || Pattern->HasAnyFlags(RF_Transient | RF_ClassDefaultObject))
		{
			OutError = TEXT("TargetPatterns에 저장 가능한 패턴 DA를 지정하세요.");
			return false;
		}
		if (Pattern->PatternID.IsNone() || PatternIDs.Contains(Pattern->PatternID) || !Rows.Contains(Pattern->PatternID))
		{
			OutError = FString::Printf(TEXT("패턴 DA의 PatternID가 비어 있거나 중복되거나 시트에 없습니다: %s (%s)"),
				*Pattern->GetName(), *Pattern->PatternID.ToString());
			return false;
		}
		PatternIDs.Add(Pattern->PatternID);
		if (bImportAbility)
		{
			const UClass* AbilityClass = Pattern->AbilityClass.Get();
			const UBlueprint* Blueprint = AbilityClass ? Cast<UBlueprint>(AbilityClass->ClassGeneratedBy) : nullptr;
			if (!AbilityClass || !AbilityClass->IsChildOf(UBossAttackAbility::StaticClass()) || !IsValid(Blueprint)
				|| Blueprint->GetPackage() == GetTransientPackage() || Blueprint->HasAnyFlags(RF_Transient))
			{
				OutError = FString::Printf(TEXT("공격 설정을 적용할 저장 가능한 BossAttackAbility Blueprint를 연결하세요: %s"), *Pattern->GetName());
				return false;
			}
		}
	}
	// 행과 모든 대상 ID/GA를 먼저 검증한다. 실패 시 DT/DA/GA 모두 수정하지 않는다.
	const FScopedTransaction Transaction(NSLOCTEXT("Ter", "ImportBossPatternBalance", "Import Boss Pattern Balance"));
	FScopedDataTableEditNotification TableEdit(TargetTable);
	for (const auto& Entry : Rows)
	{
		TargetTable->AddRow(Entry.Key, Entry.Value);
	}
	for (UBossPatternData* Asset : TargetPatterns)
	{
		const FBossPatternBalanceTableRow& Row = Rows[Asset->PatternID];
		Asset->Modify();
		Asset->BaseUtility = Row.BaseUtility;
		Asset->DistanceUtility = Row.DistanceUtility;
		Asset->IdealMinDistance = Row.IdealMinDistance;
		Asset->IdealMaxDistance = Row.IdealMaxDistance;
		Asset->DistanceFalloff = Row.DistanceFalloff;
		Asset->bUseHardRange = Row.UseHardRange;
		Asset->HardMinDistance = Row.HardMinDistance;
		Asset->HardMaxDistance = Row.HardMaxDistance;
		Asset->CooldownTime = Row.CooldownTime;
		Asset->Damage = Row.Damage;
		Asset->PoiseDamage = Row.PoiseDamage;
		if (GetHeaders().Contains(TEXT("ReactionStage"))) { Asset->ReactionStage = Row.ReactionStage; }
		if (GetHeaders().Contains(TEXT("StartFacingTolerance"))) { Asset->StartFacingTolerance = Row.StartFacingTolerance; }
		if (GetHeaders().Contains(TEXT("CategoryTag"))) { Asset->CategoryTag = Row.CategoryTag; }
		Asset->PostEditChange();
		Asset->MarkPackageDirty();
		if (bImportAbility)
		{
			UBlueprint* Blueprint = CastChecked<UBlueprint>(Asset->AbilityClass->ClassGeneratedBy);
			UBossAttackAbility* Ability = CastChecked<UBossAttackAbility>(Asset->AbilityClass->GetDefaultObject());
			Blueprint->Modify();
			Ability->Modify();
			if (bImportTrackingSpeed) { Ability->TrackingTurnSpeed = Row.TrackingTurnSpeed; }
			if (bImportTrackingAngle) { Ability->TrackingMaxAngle = Row.TrackingMaxAngle; }
			if (bImportChasingSpeed) { Ability->WindupApproachSpeed = Row.ChasingSpeed; }
			if (bImportChasingStop) { Ability->WindupApproachStopDistance = Row.ChasingStopDistance; }
			if (bImportChasingMax) { Ability->WindupApproachMaxDistance = Row.ChasingMaxDistance; }
			if (bImportChasingRootScale) { Ability->WindupApproachMaxRootScale = Row.ChasingMaxRootScale; }
			if (bImportEveryWindow) { Ability->bWindupApproachEveryWindow = Row.WindupApproachEveryWindow; }
			if (bImportHyperArmor) { Ability->PatternHyperArmorMultiplier = Row.HyperArmorMultiplier; }
			Ability->PostEditChange();
			Blueprint->MarkPackageDirty();
		}
	}
	return true;
}
