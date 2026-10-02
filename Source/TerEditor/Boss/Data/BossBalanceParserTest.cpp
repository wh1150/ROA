#if WITH_DEV_AUTOMATION_TESTS

#include "BossBalanceDataParser.h"
#include "Boss/Data/BossBalanceData.h"
#include "Boss/BossPatternData.h"
#include "Boss/BossDebugPatternAbility.h"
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
	First->AbilityClass = UBossDebugMeleeAbility::StaticClass();
	const FString Headers = TEXT("{\"headers\":[\"RowName\",\"BaseUtility\",\"DistanceUtility\",\"IdealMinDistance\",\"IdealMaxDistance\",\"DistanceFalloff\",\"UseHardRange\",\"HardMinDistance\",\"HardMaxDistance\",\"CooldownTime\"],\"rows\":[");
	const FString Basic = TEXT("[\"Basic01\",\"0.5\",\"1\",\"0\",\"350\",\"500\",\"true\",\"0\",\"450\",\"6\"]");
	FString Result;
	TestTrue(TEXT("Valid rows update DT and existing DA"), Parser->Parse(Headers + Basic + TEXT("]}"), Result));
	const FBossPatternBalanceTableRow* Imported = PatternTable->FindRow<FBossPatternBalanceTableRow>(TEXT("Basic01"), TEXT("Test"));
	if (!TestNotNull(TEXT("Pattern DT row saved"), Imported)) { return false; }
	TestEqual(TEXT("DT cooldown matches DA"), Imported->CooldownTime, First->CooldownTime);
	TestEqual(TEXT("Imported weight"), First->BaseUtility, 0.5f);
	TestEqual(TEXT("Imported cooldown"), First->CooldownTime, 6.0f);
	TestEqual(TEXT("Preserve identity"), First->PatternID, FName(TEXT("Basic01")));
	TestTrue(TEXT("Preserve purpose"), First->Purpose == EBossPatternPurpose::Reposition);
	TestTrue(TEXT("Preserve GA connection"), First->AbilityClass == UBossDebugMeleeAbility::StaticClass());
	TestTrue(TEXT("DA becomes dirty"), Package->IsDirty());

	First->BaseUtility = 2.0f;
	Parser->TargetPatterns.Add(Second);
	const FString Invalid = TEXT("[\"Heavy01\",\"1\",\"2\",\"600\",\"250\",\"500\",\"true\",\"0\",\"650\",\"4\"]");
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

	UDataTable* Balance = NewObject<UDataTable>(Package, NAME_None, RF_Transactional);
	Balance->RowStruct = FBossBalanceTableRow::StaticStruct();
	UBossBalanceDataParser* CommonParser = NewObject<UBossBalanceDataParser>();
	CommonParser->TargetTable = Balance;
	const FString Common = TEXT("{\"headers\":[\"RowName\",\"MaxHealth\",\"MaxPoise\",\"MoveSpeed\",\"MoveRotationSpeed\",\"AttackTurnSpeed\",\"TurnToTargetSpeed\",\"AttackFacingTolerance\",\"ApproachDistance\",\"RepositionDistance\",\"RepositionAngle\",\"RecentHistorySize\",\"RecentPatternPenalty\"],\"rows\":[[\"Crunch\",\"2000\",\"150\",\"500\",\"360\",\"180\",\"180\",\"15\",\"650\",\"650\",\"100\",\"3\",\"0.5\"]]}");
	TestTrue(TEXT("Common balance import"), CommonParser->Parse(Common, Result));
	const FBossBalanceTableRow* CommonRow = Balance->FindRow<FBossBalanceTableRow>(TEXT("Crunch"), TEXT("Test"));
	if (!TestNotNull(TEXT("Common DT row saved"), CommonRow)) { return false; }
	TestEqual(TEXT("Common health imported"), CommonRow->MaxHealth, 2000.0f);
	Package->SetDirtyFlag(false);
	return true;
}
#endif
