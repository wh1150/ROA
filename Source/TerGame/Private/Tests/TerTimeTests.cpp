#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/TerTimeControlSubsystem.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTimeBasisTest,
	"Ter.System.Time.Basis",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTimeBasisTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("World follows global slow motion"),
		TerTime::GetDeltaSeconds(0.25f, 1.0f, ETerTimeBasis::World, 4.0f), 0.25f);
	TestEqual(TEXT("Player compensation restores normal speed"),
		TerTime::GetDeltaSeconds(0.25f, 1.0f, ETerTimeBasis::Player, 4.0f), 1.0f);
	TestEqual(TEXT("Player without compensation stays slowed"),
		TerTime::GetDeltaSeconds(0.25f, 1.0f, ETerTimeBasis::Player, 1.0f), 0.25f);
	TestEqual(TEXT("Real time ignores global and player dilation"),
		TerTime::GetDeltaSeconds(0.25f, 1.0f, ETerTimeBasis::Real, 4.0f), 1.0f);
	TestEqual(TEXT("Paused world stops player time"),
		TerTime::GetDeltaSeconds(0.0f, 1.0f, ETerTimeBasis::Player, 4.0f), 0.0f);
	TestEqual(TEXT("Paused world stops world time"),
		TerTime::GetDeltaSeconds(0.0f, 1.0f, ETerTimeBasis::World, 4.0f), 0.0f);
	TestEqual(TEXT("Real time continues while the world is paused"),
		TerTime::GetDeltaSeconds(0.0f, 1.0f, ETerTimeBasis::Real, 4.0f), 1.0f);
	TestEqual(TEXT("Zero player dilation stops player time"),
		TerTime::GetDeltaSeconds(1.0f, 1.0f, ETerTimeBasis::Player, 0.0f), 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTimeClockTest,
	"Ter.System.Time.Clock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTimeClockTest::RunTest(const FString& Parameters)
{
	FTerTimeClock WorldClock;
	FTerTimeClock PlayerClock;
	FTerTimeClock RealClock;
	const FTerTimeSample Start{100.0, 200.0};
	WorldClock.Reset(Start);
	PlayerClock.Reset(Start);
	RealClock.Reset(Start);

	const FTerTimeSample SlowMotion{100.25, 201.0};
	TestEqual(TEXT("World clock follows elapsed world seconds"),
		WorldClock.Advance(SlowMotion, ETerTimeBasis::World, 4.0f), 0.25f);
	TestEqual(TEXT("Player clock compensates for global slow motion"),
		PlayerClock.Advance(SlowMotion, ETerTimeBasis::Player, 4.0f), 1.0f);
	TestEqual(TEXT("Real clock follows elapsed real seconds"),
		RealClock.Advance(SlowMotion, ETerTimeBasis::Real, 4.0f), 1.0f);

	const FTerTimeSample ChangedDilation{100.5, 202.0};
	TestEqual(TEXT("Player clock uses the current dilation on each advance"),
		PlayerClock.Advance(ChangedDilation, ETerTimeBasis::Player, 2.0f), 0.5f);
	const FTerTimeSample Paused{100.5, 204.0};
	TestEqual(TEXT("Pause does not consume player lifetime"),
		PlayerClock.Advance(Paused, ETerTimeBasis::Player, 2.0f), 0.0f);
	TestEqual(TEXT("Real clock includes time spent paused"),
		RealClock.Advance(Paused, ETerTimeBasis::Real, 2.0f), 3.0f);
	TestEqual(TEXT("Reading the same sample twice does not advance time"),
		PlayerClock.Advance(Paused, ETerTimeBasis::Player, 2.0f), 0.0f);

	PlayerClock.Reset({110.0, 220.0});
	TestEqual(TEXT("Refresh excludes time before the new baseline"),
		PlayerClock.Advance({110.5, 221.0}, ETerTimeBasis::Player, 2.0f), 1.0f);
	FTerTimeClock FreshClock;
	TestEqual(TEXT("An uninitialized clock does not count time since world creation"),
		FreshClock.Advance(Start, ETerTimeBasis::Player, 1.0f), 0.0f);
	TestEqual(TEXT("An automatically initialized clock advances on the next sample"),
		FreshClock.Advance({101.0, 201.0}, ETerTimeBasis::Player, 1.0f), 1.0f);
	return true;
}

#endif
