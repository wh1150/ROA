#if WITH_DEV_AUTOMATION_TESTS

#include "TerBossBalanceDataParser.h"
#include "Boss/Data/TerBossBalanceData.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/Ability/TerBossAttackAbility.h"
#include "Boss/TerBossGameplayTags.h"
#include "Engine/Blueprint.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossBalanceParserTest, "Ter.Boss.SheetImport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossBalanceParserTest::RunTest(const FString& Parameters)
{
	UPackage* Package = CreatePackage(TEXT("/Temp/BossSheetImportTest"));
	UBossPatternData* First = NewObject<UBossPatternData>(Package, NAME_None, RF_Transactional);
	UBossPatternData* Second = NewObject<UBossPatternData>(Package, NAME_None, RF_Transactional);
	UBossPatternBalanceDataParser* Parser = NewObject<UBossPatternBalanceDataParser>();
	TStrongObjectPtr<UBossPatternBalanceDataParser> ParserGuard(Parser);
	TStrongObjectPtr<UBossPatternData> SecondGuard(Second);
	UDataTable* PatternTable = NewObject<UDataTable>(Package, NAME_None, RF_Transactional);
	PatternTable->RowStruct = FBossPatternBalanceTableRow::StaticStruct();
	Parser->TargetTable = PatternTable;
	Parser->TargetPatterns.Add(First);
	First->PatternID = TEXT("Basic01");
	Second->PatternID = TEXT("Heavy01");
	First->Purpose = EBossPatternPurpose::Reposition;
	First->AbilityClass = UBossAttackAbility::StaticClass();
	First->StartFacingTolerance = 45.0f;
	First->CategoryTag = BossGameplayTags::Category_Heavy;
	const FString Headers = TEXT("{\"headers\":[\"RowName\",\"Damage\",\"PoiseDamage\",\"BaseUtility\",\"DistanceUtility\",\"IdealMinDistance\",\"IdealMaxDistance\",\"DistanceFalloff\",\"UseHardRange\",\"HardMinDistance\",\"HardMaxDistance\",\"CooldownTime\"],\"rows\":[");
	const FString Basic = TEXT("[\"Basic01\",\"20\",\"10\",\"0.5\",\"1\",\"0\",\"350\",\"500\",\"true\",\"0\",\"450\",\"6\"]");
	FString Result;
	TestTrue(TEXT("Valid rows update DT and existing DA"), Parser->Parse(Headers + Basic + TEXT("]}"), Result));
	const FBossPatternBalanceTableRow* Imported = PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"));
	if (!TestNotNull(TEXT("Pattern DT row saved"), Imported)) { return false; }
	TestEqual(TEXT("DT cooldown matches DA"), Imported->CooldownTime, First->CooldownTime);
	TestEqual(TEXT("Imported weight"), First->BaseUtility, 0.5f);
	TestEqual(TEXT("Imported cooldown"), First->CooldownTime, 6.0f);
	TestEqual(TEXT("Old sheet preserves manually set facing"), First->StartFacingTolerance, 45.0f);
	TestTrue(TEXT("Old sheet preserves manually set category"), First->CategoryTag == BossGameplayTags::Category_Heavy);
	TestEqual(TEXT("Preserve identity"), First->PatternID, FName(TEXT("Basic01")));
	TestTrue(TEXT("Preserve purpose"), First->Purpose == EBossPatternPurpose::Reposition);
	TestTrue(TEXT("Preserve GA connection"), First->AbilityClass == UBossAttackAbility::StaticClass());
	TestTrue(TEXT("DA becomes dirty"), Package->IsDirty());

	First->BaseUtility = 2.0f;
	Parser->TargetPatterns.Add(Second);
	const FString Invalid = TEXT("[\"Heavy01\",\"35\",\"10\",\"1\",\"2\",\"600\",\"250\",\"500\",\"true\",\"0\",\"650\",\"4\"]");
	AddExpectedError(TEXT("최소 거리가 최대 거리보다 큽니다."), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Invalid second row rejects entire import"), Parser->Parse(Headers + Basic + TEXT(",") + Invalid + TEXT("]}"), Result));
	TestEqual(TEXT("First DA preserved when later row fails"), First->BaseUtility, 2.0f);
	TestEqual(TEXT("Invalid DA preserved"), Second->IdealMinDistance, 0.0f);
	TestEqual(TEXT("DT preserved when later row fails"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->BaseUtility, 0.5f);
	TestEqual(TEXT("Invalid row not added to DT"), PatternTable->GetRowNames().Num(), 1);

	AddExpectedError(TEXT("RowName이 중복되었습니다."), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Duplicate row rejected"), Parser->Parse(Headers + Basic + TEXT(",") + Basic + TEXT("]}"), Result));
	TestEqual(TEXT("Duplicate import preserves DA"), First->BaseUtility, 2.0f);

	TestFalse(TEXT("Missing DA ID rejects import before editing DT"), Parser->Parse(Headers + Basic + TEXT("]}"), Result));
	TestEqual(TEXT("Missing ID leaves DA unchanged"), First->BaseUtility, 2.0f);
	TestEqual(TEXT("Missing ID leaves DT unchanged"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->BaseUtility, 0.5f);

	// DA를 연결하지 않은 행도 DT에는 저장하여 아직 준비 중인 패턴을 관리할 수 있다.
	Parser->TargetPatterns.Reset();
	TestTrue(TEXT("DT-only pattern import supported"), Parser->Parse(Headers + Basic + TEXT("]}"), Result));
	TestEqual(TEXT("Unregistered DA not modified"), First->BaseUtility, 2.0f);

	Parser->TargetPatterns.Add(First);
	FString FacingHeaders = Headers;
	FacingHeaders.ReplaceInline(TEXT("\"CooldownTime\""), TEXT("\"CooldownTime\",\"StartFacingTolerance\""));
	FString FacingBasic = Basic;
	FacingBasic.ReplaceInline(TEXT("\"6\"]"), TEXT("\"6\",\"30\"]"));
	TestTrue(TEXT("Optional facing column updates DT and DA"), Parser->Parse(FacingHeaders + FacingBasic + TEXT("]}"), Result));
	TestEqual(TEXT("Facing copied to DA"), First->StartFacingTolerance, 30.0f);
	TestEqual(TEXT("Facing saved to DT"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->StartFacingTolerance, 30.0f);
	FacingBasic.ReplaceInline(TEXT("\"30\"]"), TEXT("\"181\"]"));
	AddExpectedError(TEXT("값의 타입 또는 허용 범위가 잘못되었습니다."), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Invalid facing rejects import"), Parser->Parse(FacingHeaders + FacingBasic + TEXT("]}"), Result));
	TestEqual(TEXT("Invalid facing leaves DA unchanged"), First->StartFacingTolerance, 30.0f);

	FString CategoryHeaders = FacingHeaders;
	CategoryHeaders.ReplaceInline(TEXT("\"StartFacingTolerance\""), TEXT("\"StartFacingTolerance\",\"CategoryTag\""));
	FString CategoryBasic = Basic;
	CategoryBasic.ReplaceInline(TEXT("\"6\"]"), TEXT("\"6\",\"45\",\"Boss.Pattern.Category.Basic\"]"));
	TestTrue(TEXT("Sheet imports category and facing together"), Parser->Parse(CategoryHeaders + CategoryBasic + TEXT("]}"), Result));
	TestTrue(TEXT("Category copied to DA"), First->CategoryTag == BossGameplayTags::Category_Basic);
	TestEqual(TEXT("Combined import copies facing"), First->StartFacingTolerance, 45.0f);
	TestTrue(TEXT("Category saved to DT"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->CategoryTag == BossGameplayTags::Category_Basic);

	FString InvalidCategory = CategoryBasic;
	InvalidCategory.ReplaceInline(TEXT("Basic01"), TEXT("Heavy01"));
	InvalidCategory.ReplaceInline(TEXT("Boss.Pattern.Category.Basic"), TEXT("Boss.Pattern.Category.Typo"));
	Parser->TargetPatterns.Add(Second);
	First->BaseUtility = 3.0f;
	FString ChangedCategoryBasic = CategoryBasic;
	ChangedCategoryBasic.ReplaceInline(TEXT("\"0.5\""), TEXT("\"9\""));
	AddExpectedError(TEXT("등록되지 않은 Gameplay Tag입니다."), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Invalid tag rejects entire import"), Parser->Parse(CategoryHeaders + ChangedCategoryBasic + TEXT(",") + InvalidCategory + TEXT("]}"), Result));
	TestEqual(TEXT("Later tag failure preserves first DA"), First->BaseUtility, 3.0f);
	TestEqual(TEXT("Later tag failure preserves DT"), PatternTable->GetRowNames().Num(), 1);
	TestEqual(TEXT("Later tag failure preserves first DT row values"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->BaseUtility, 0.5f);
	TestTrue(TEXT("Later tag failure preserves category"), First->CategoryTag == BossGameplayTags::Category_Basic);
	Parser->TargetPatterns.Remove(Second);

	FString NoCategory = CategoryBasic;
	NoCategory.ReplaceInline(TEXT("Boss.Pattern.Category.Basic"), TEXT("None"));
	TestTrue(TEXT("None explicitly clears category"), Parser->Parse(CategoryHeaders + NoCategory + TEXT("]}"), Result));
	TestFalse(TEXT("DA category cleared"), First->CategoryTag.IsValid());
	TestFalse(TEXT("DT category cleared"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->CategoryTag.IsValid());

	UDataTable* Balance = NewObject<UDataTable>(Package, NAME_None, RF_Transactional);
	Balance->RowStruct = FBossBalanceTableRow::StaticStruct();
	UBossBalanceDataParser* CommonParser = NewObject<UBossBalanceDataParser>();
	CommonParser->TargetTable = Balance;
	const FString Common = TEXT("{\"headers\":[\"RowName\",\"MaxHealth\",\"MaxPoise\",\"MoveSpeed\",\"MoveRotationSpeed\",\"AttackTurnSpeed\",\"TurnToTargetSpeed\",\"AttackFacingTolerance\",\"ApproachDistance\",\"RepositionDistance\",\"RepositionAngle\",\"RecentHistorySize\",\"RecentPatternPenalty\"],\"rows\":[[\"Crunch\",\"2000\",\"150\",\"500\",\"360\",\"180\",\"360\",\"15\",\"650\",\"650\",\"100\",\"3\",\"0.5\"]]}");
	TestTrue(TEXT("Common balance import"), CommonParser->Parse(Common, Result));
	const FBossBalanceTableRow* CommonRow = Balance->FindRow<FBossBalanceTableRow>(TEXT("Crunch"), TEXT("Test"));
	if (!TestNotNull(TEXT("Common DT row saved"), CommonRow)) { return false; }
	TestEqual(TEXT("Common health imported"), CommonRow->MaxHealth, 2000.0f);
	TestEqual(TEXT("Sheet turn speed is stored in DT"), CommonRow->TurnToTargetSpeed, 360.0f);
	FBossBalanceTableRow TunedRow = *CommonRow;
	TunedRow.AttackTurnSpeed = 45.0f;
	Balance->AddRow(TEXT("Crunch"), TunedRow);
	FString NoOptional = Common;
	NoOptional.ReplaceInline(TEXT("\"AttackTurnSpeed\",\"TurnToTargetSpeed\",\"AttackFacingTolerance\","), TEXT("\"TurnToTargetSpeed\","));
	NoOptional.ReplaceInline(TEXT("\"360\",\"180\",\"360\",\"15\","), TEXT("\"360\",\"360\","));
	TestTrue(TEXT("Import without optional columns"), CommonParser->Parse(NoOptional, Result));
	TestEqual(TEXT("Missing optional column keeps DT value"),
		Balance->FindRow<FBossBalanceTableRow>(TEXT("Crunch"), TEXT("Test"))->AttackTurnSpeed, 45.0f);
	FString InvalidHealth = Common;
	InvalidHealth.ReplaceInline(TEXT("\"2000\""), TEXT("\"0\""));
	AddExpectedError(TEXT("값의 타입 또는 허용 범위가 잘못되었습니다."), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Zero health rejected"), CommonParser->Parse(InvalidHealth, Result));
	FString MissingDamageHeaders = Headers;
	MissingDamageHeaders.ReplaceInline(TEXT("\"Damage\","), TEXT(""));
	FString MissingDamageBasic = Basic;
	MissingDamageBasic.ReplaceInline(TEXT("\"Basic01\",\"20\",\"10\","), TEXT("\"Basic01\",\"10\","));
	TestFalse(TEXT("Missing Damage column rejects import"), Parser->Parse(MissingDamageHeaders + MissingDamageBasic + TEXT("]}"), Result));
	TestTrue(TEXT("Missing Damage explains required columns"), Result.Contains(TEXT("Damage 또는 PoiseDamage")));
	TestEqual(TEXT("Missing Damage preserves DA"), First->Damage, 20.0f);
	TestEqual(TEXT("Missing Damage preserves DT"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->Damage, 20.0f);
	TestTrue(TEXT("Damage column imports"), Parser->Parse(Headers + Basic + TEXT("]}"), Result));
	TestEqual(TEXT("Pattern damage saved to DA"), First->Damage, 20.0f);
	TestEqual(TEXT("Pattern damage saved to DT"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->Damage, 20.0f);
	TestEqual(TEXT("Pattern poise damage saved to DA"), First->PoiseDamage, 10.0f);
	TestEqual(TEXT("Pattern poise damage saved to DT"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->PoiseDamage, 10.0f);
	FString NegativeDamageBasic = Basic;
	NegativeDamageBasic.ReplaceInline(TEXT("\"Basic01\",\"20\","), TEXT("\"Basic01\",\"-1\","));
	AddExpectedError(TEXT("값의 타입 또는 허용 범위가 잘못되었습니다."), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Negative damage rejects import"), Parser->Parse(Headers + NegativeDamageBasic + TEXT("]}"), Result));
	TestEqual(TEXT("Failed damage import preserves DA"), First->Damage, 20.0f);
	TestEqual(TEXT("Failed damage import preserves DT"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->Damage, 20.0f);

	UBlueprint* AbilityBlueprint = FKismetEditorUtilities::CreateBlueprint(UBossAttackAbility::StaticClass(), Package,
		MakeUniqueObjectName(Package, UBlueprint::StaticClass(), TEXT("TrackingAbility")), BPTYPE_Normal,
		UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
	TStrongObjectPtr<UBlueprint> AbilityBlueprintGuard(AbilityBlueprint);
	FKismetEditorUtilities::CompileBlueprint(AbilityBlueprint);
	First->AbilityClass = AbilityBlueprint->GeneratedClass;
	UBossAttackAbility* Ability = CastChecked<UBossAttackAbility>(First->AbilityClass->GetDefaultObject());
	FString HyperArmorHeaders = Headers;
	HyperArmorHeaders.ReplaceInline(TEXT("\"CooldownTime\""), TEXT("\"CooldownTime\",\"HyperArmorMultiplier\""));
	FString HyperArmorBasic = Basic;
	HyperArmorBasic.ReplaceInline(TEXT("\"6\"]"), TEXT("\"6\",\"0.3\"]"));
	TestTrue(TEXT("Hyper armor column alone updates DT and GA"), Parser->Parse(HyperArmorHeaders + HyperArmorBasic + TEXT("]}"), Result));
	TestEqual(TEXT("Hyper armor copied to GA"), Ability->PatternHyperArmorMultiplier, 0.3f);
	TestEqual(TEXT("Hyper armor stored in DT"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->HyperArmorMultiplier, 0.3f);
	FKismetEditorUtilities::CompileBlueprint(AbilityBlueprint);
	Ability = CastChecked<UBossAttackAbility>(First->AbilityClass->GetDefaultObject());
	TestEqual(TEXT("Hyper armor survives Blueprint compile"), Ability->PatternHyperArmorMultiplier, 0.3f);
	TestTrue(TEXT("Old sheet without hyper armor still imports"), Parser->Parse(Headers + Basic + TEXT("]}"), Result));
	TestEqual(TEXT("Missing hyper armor column preserves GA"), Ability->PatternHyperArmorMultiplier, 0.3f);
	for (const FString& Value : { TEXT("0"), TEXT("1") })
	{
		FString BoundaryRow = HyperArmorBasic;
		BoundaryRow.ReplaceInline(TEXT("\"0.3\"]"), *FString::Printf(TEXT("\"%s\"]"), *Value));
		TestTrue(TEXT("Hyper armor accepts zero and one"), Parser->Parse(HyperArmorHeaders + BoundaryRow + TEXT("]}"), Result));
		TestEqual(TEXT("Boundary hyper armor copied to GA"), Ability->PatternHyperArmorMultiplier, FCString::Atof(*Value));
	}
	for (const FString& Value : { TEXT("-0.1"), TEXT("1.1"), TEXT("nan"), TEXT("") })
	{
		FString InvalidRow = HyperArmorBasic;
		InvalidRow.ReplaceInline(TEXT("\"0.3\"]"), *FString::Printf(TEXT("\"%s\"]"), *Value));
		if (Value.IsEmpty()) { AddExpectedError(TEXT("필수 셀이 비어 있습니다:"), EAutomationExpectedErrorFlags::Contains, 1); }
		AddExpectedError(TEXT("값의 타입 또는 허용 범위가 잘못되었습니다."), EAutomationExpectedErrorFlags::Contains, 1);
		TestFalse(TEXT("Invalid hyper armor rejects import"), Parser->Parse(HyperArmorHeaders + InvalidRow + TEXT("]}"), Result));
		TestEqual(TEXT("Invalid hyper armor preserves GA"), Ability->PatternHyperArmorMultiplier, 1.0f);
		TestEqual(TEXT("Invalid hyper armor preserves DT"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->HyperArmorMultiplier, 1.0f);
	}
	FString TrackingHeaders = Headers;
	TrackingHeaders.ReplaceInline(TEXT("\"CooldownTime\""), TEXT("\"CooldownTime\",\"TrackingTurnSpeed\",\"TrackingMaxAngle\""));
	FString TrackingBasic = Basic;
	TrackingBasic.ReplaceInline(TEXT("\"6\"]"), TEXT("\"6\",\"360\",\"120\"]"));
	Package->SetDirtyFlag(false);
	TestTrue(TEXT("Tracking columns import into DT and GA"), Parser->Parse(TrackingHeaders + TrackingBasic + TEXT("]}"), Result));
	TestEqual(TEXT("Tracking speed copied to GA"), Ability->TrackingTurnSpeed, 360.0f);
	TestEqual(TEXT("Tracking angle copied to GA"), Ability->TrackingMaxAngle, 120.0f);
	TestEqual(TEXT("Tracking speed stored in DT"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->TrackingTurnSpeed, 360.0f);
	TestTrue(TEXT("GA package marked for existing auto-save"), AbilityBlueprint->GetPackage()->IsDirty());
	FKismetEditorUtilities::CompileBlueprint(AbilityBlueprint);
	Ability = CastChecked<UBossAttackAbility>(First->AbilityClass->GetDefaultObject());
	TestEqual(TEXT("Imported tracking survives Blueprint compile"), Ability->TrackingMaxAngle, 120.0f);
	TestTrue(TEXT("Old sheet still imports with GA connected"), Parser->Parse(Headers + Basic + TEXT("]}"), Result));
	TestEqual(TEXT("Missing tracking columns preserve GA speed"), Ability->TrackingTurnSpeed, 360.0f);
	TestEqual(TEXT("Missing tracking columns preserve GA angle"), Ability->TrackingMaxAngle, 120.0f);

	FString ChasingHeaders = TrackingHeaders;
	ChasingHeaders.ReplaceInline(TEXT("\"TrackingMaxAngle\""), TEXT("\"TrackingMaxAngle\",\"ChasingSpeed\",\"ChasingStopDistance\",\"ChasingMaxDistance\",\"WindupApproachEveryWindow\""));
	FString ChasingBasic = TrackingBasic;
	ChasingBasic.ReplaceInline(TEXT("\"360\",\"120\"]"), TEXT("\"360\",\"120\",\"300\",\"220\",\"200\",\"TRUE\"]"));
	TestTrue(TEXT("Chasing columns import into DT and GA"), Parser->Parse(ChasingHeaders + ChasingBasic + TEXT("]}"), Result));
	TestTrue(TEXT("Every-window chasing copied to GA"), Ability->bWindupApproachEveryWindow);
	TestEqual(TEXT("Chasing speed copied to GA"), Ability->WindupApproachSpeed, 300.0f);
	TestEqual(TEXT("Chasing stop distance copied to GA"), Ability->WindupApproachStopDistance, 220.0f);
	TestEqual(TEXT("Chasing max distance copied to GA"), Ability->WindupApproachMaxDistance, 200.0f);
	TestEqual(TEXT("Chasing stop distance stored in DT"), PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"))->ChasingStopDistance, 220.0f);
	TestTrue(TEXT("Sheet without chasing columns still imports"), Parser->Parse(TrackingHeaders + TrackingBasic + TEXT("]}"), Result));
	TestEqual(TEXT("Missing chasing columns preserve GA speed"), Ability->WindupApproachSpeed, 300.0f);
	FString NegativeChasing = ChasingBasic;
	NegativeChasing.ReplaceInline(TEXT("\"300\",\"220\",\"200\",\"TRUE\"]"), TEXT("\"300\",\"-1\",\"200\",\"TRUE\"]"));
	AddExpectedError(TEXT("값의 타입 또는 허용 범위가 잘못되었습니다."), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Negative chasing distance rejects import"), Parser->Parse(ChasingHeaders + NegativeChasing + TEXT("]}"), Result));
	TestEqual(TEXT("Rejected chasing preserves GA"), Ability->WindupApproachStopDistance, 220.0f);
	FString ScaleHeaders = ChasingHeaders;
	ScaleHeaders.ReplaceInline(TEXT("\"WindupApproachEveryWindow\""), TEXT("\"WindupApproachEveryWindow\",\"ChasingMaxRootScale\""));
	FString ScaleBasic = ChasingBasic;
	ScaleBasic.ReplaceInline(TEXT("\"TRUE\"]"), TEXT("\"TRUE\",\"2.5\"]"));
	TestTrue(TEXT("Chasing root scale column imports"), Parser->Parse(ScaleHeaders + ScaleBasic + TEXT("]}"), Result));
	TestEqual(TEXT("Chasing root scale copied to GA"), Ability->WindupApproachMaxRootScale, 2.5f);
	TestTrue(TEXT("Sheet without root scale column still imports"), Parser->Parse(ChasingHeaders + ChasingBasic + TEXT("]}"), Result));
	TestEqual(TEXT("Missing root scale column preserves GA"), Ability->WindupApproachMaxRootScale, 2.5f);

	for (const FString& BadTracking : { TEXT("\"-2\",\"120\""), TEXT("\"360\",\"181\""), TEXT("\"\",\"120\"") })
	{
		FString InvalidTracking = TrackingBasic;
		InvalidTracking.ReplaceInline(TEXT("\"360\",\"120\""), *BadTracking);
		if (BadTracking.StartsWith(TEXT("\"\"")))
		{
			AddExpectedError(TEXT("필수 셀이 비어 있습니다:"), EAutomationExpectedErrorFlags::Contains, 1);
		}
		AddExpectedError(TEXT("값의 타입 또는 허용 범위가 잘못되었습니다."), EAutomationExpectedErrorFlags::Contains, 1);
		TestFalse(TEXT("Invalid tracking rejects import"), Parser->Parse(TrackingHeaders + InvalidTracking + TEXT("]}"), Result));
		TestEqual(TEXT("Rejected tracking preserves GA"), Ability->TrackingTurnSpeed, 360.0f);
	}
	First->BaseUtility = 7.0f;
	Parser->TargetPatterns.Add(Second);
	FString TrackingSecond = TrackingBasic;
	TrackingSecond.ReplaceInline(TEXT("Basic01"), TEXT("Heavy01"));
	TestFalse(TEXT("Missing later GA rejects entire import"), Parser->Parse(TrackingHeaders + TrackingBasic + TEXT(",") + TrackingSecond + TEXT("]}"), Result));
	TestEqual(TEXT("Missing GA preserves first DA"), First->BaseUtility, 7.0f);
	TestEqual(TEXT("Missing GA preserves DT"), PatternTable->GetRowNames().Num(), 1);
	TestEqual(TEXT("Missing GA preserves first GA"), Ability->TrackingMaxAngle, 120.0f);
	Parser->TargetPatterns.Remove(Second);
	First->AbilityClass = UBossAttackAbility::StaticClass();
	TestFalse(TEXT("Native class defaults cannot be overwritten by sheet"), Parser->Parse(TrackingHeaders + TrackingBasic + TEXT("]}"), Result));
	Package->SetDirtyFlag(false);
	return true;
}
#endif
