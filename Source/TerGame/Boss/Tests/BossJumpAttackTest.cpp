#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/BossJumpAttackAbility.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossJumpLandingTest, "Ter.Boss.JumpAttackLanding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossJumpLandingTest::RunTest(const FString& Parameters)
{
	const FVector Boss(0.0f, 0.0f, 100.0f);

	// 정면 타겟: 타겟보다 Offset만큼 앞에 착지하고 보스 Z를 유지한다.
	TestEqual(TEXT("Straight landing"), UBossJumpAttackAbility::ComputeLandingLocation(Boss, FVector(1000.0f, 0.0f, 0.0f), 200.0f),
		FVector(800.0f, 0.0f, 100.0f));

	// 대각선 타겟: 보스->타겟 수평 방향으로 Offset만큼 뺀다.
	const FVector Diagonal = UBossJumpAttackAbility::ComputeLandingLocation(Boss, FVector(600.0f, 800.0f, 300.0f), 200.0f);
	TestTrue(TEXT("Diagonal landing"), Diagonal.Equals(FVector(480.0f, 640.0f, 100.0f), 0.01f));

	// 최대 거리 제한 없음: 먼 타겟도 그대로 따라간다.
	TestEqual(TEXT("Far landing"), UBossJumpAttackAbility::ComputeLandingLocation(Boss, FVector(0.0f, 5000.0f, 0.0f), 200.0f),
		FVector(0.0f, 4800.0f, 100.0f));

	// Offset 이내의 타겟은 제자리 착지로 처리한다.
	TestEqual(TEXT("Too close keeps position"), UBossJumpAttackAbility::ComputeLandingLocation(Boss, FVector(150.0f, 0.0f, 0.0f), 200.0f),
		Boss);
	return true;
}

#endif
