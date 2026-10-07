#if WITH_DEV_AUTOMATION_TESTS

#include "BossBalanceDataParser.h"
#include "Boss/Data/BossBalanceData.h"
#include "Boss/BossPatternData.h"
#include "Boss/BossAttackAbility.h"
#include "Boss/BossGameplayTags.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossBalanceParserTest, "Ter.Boss.SheetImport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossBalanceParserTest::RunTest(const FString& Parameters)
{
	UPackage* Package = CreatePackage(TEXT("/Temp/BossSheetImportTest"));
	UBossPatternData* First = NewObject<UBossPatternData>(Package, NAME_None, RF_Transactional);
	UBossPatternData* Second = NewObject<UBossPatternData>(Package, NAME_None, RF_Transactional);
	UBossPatternBalanceDataParser* Parser = NewObject<UBossPatternBalanceDataParser>();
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
	const FString Common = TEXT("{\"headers\":[\"RowName\",\"MaxHealth\",\"MaxPoise\",\"MoveSpeed\",\"MoveRotationSpeed\",\"AttackTurnSpeed\",\"TurnToTargetSpeed\",\"AttackFacingTolerance\",\"ApproachDistance\",\"RepositionDistance\",\"RepositionAngle\",\"RecentHistorySize\",\"RecentPatternPenalty\",\"WeakArmor\",\"StrongArmor\",\"SpecialArmor\",\"ArmorDamageReduction\"],\"rows\":[[\"Crunch\",\"2000\",\"150\",\"500\",\"360\",\"180\",\"360\",\"15\",\"650\",\"650\",\"100\",\"3\",\"0.5\",\"6\",\"4\",\"2\",\"50\"]]}");
	TestTrue(TEXT("Common balance import"), CommonParser->Parse(Common, Result));
	const FBossBalanceTableRow* CommonRow = Balance->FindRow<FBossBalanceTableRow>(TEXT("Crunch"), TEXT("Test"));
	if (!TestNotNull(TEXT("Common DT row saved"), CommonRow)) { return false; }
	TestEqual(TEXT("Common health imported"), CommonRow->MaxHealth, 2000.0f);
	TestEqual(TEXT("Sheet turn speed is stored in DT"), CommonRow->TurnToTargetSpeed, 360.0f);
	TestEqual(TEXT("Weak armor imported"), CommonRow->WeakArmor, 6);
	TestEqual(TEXT("Special armor imported"), CommonRow->SpecialArmor, 2);
	TestEqual(TEXT("Armor reduction imported as percent"), CommonRow->ArmorDamageReduction, 50.0f);
	FString InvalidArmor = Common;
	InvalidArmor.ReplaceInline(TEXT("\"50\"]]"), TEXT("\"150\"]]"));
	AddExpectedError(TEXT("값의 타입 또는 허용 범위가 잘못되었습니다."), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Armor reduction above 100 percent rejected"), CommonParser->Parse(InvalidArmor, Result));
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
	Package->SetDirtyFlag(false);
	return true;
}
#endif
