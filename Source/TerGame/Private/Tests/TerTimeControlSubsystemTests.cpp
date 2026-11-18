#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/TerTimeControlSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSharedPlayerClockTest,
	"Ter.TimeControl.SharedPlayerClock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSharedPlayerClockTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	auto* Time = World->GetSubsystem<UTerTimeControlSubsystem>();
	if (!TestNotNull(TEXT("Time control subsystem"), Time)) return false;
	TestFalse(TEXT("Unused subsystem does not tick"), Time->IsTickable());
	Time->SetTimePlayer(nullptr);
	TestFalse(TEXT("No player does not start ticking"), Time->IsTickable());
	ACharacter* First = World->SpawnActor<ACharacter>();
	AActor* Second = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("First player"), First) || !TestNotNull(TEXT("Second player"), Second)) return false;
	First->CustomTimeDilation = 4.0f;
	Second->CustomTimeDilation = 2.0f;
	Time->SetTimePlayer(First);
	TestTrue(TEXT("A designated player enables ticking without slow motion"), Time->IsTickable());
	World->TimeSeconds = 0.25;
	World->RealTimeSeconds = 1.0;
	TestEqual(TEXT("Consumers share the first player's compensated time"), Time->GetTimeSeconds(ETerTimeBasis::Player), 1.0);
	Time->RequestHitStop(First, nullptr, 10.0f, 0.0f);
	TestTrue(TEXT("Hit stop pauses player animation"), First->GetMesh()->bPauseAnims);
	First->CustomTimeDilation = 8.0f;
	Time->Tick(100.0f);
	TestEqual(TEXT("Tick and repeated reads do not count one world step twice"), Time->GetTimeSeconds(ETerTimeBasis::Player), 1.0);
	First->CustomTimeDilation = 2.0f;
	World->TimeSeconds = 0.5;
	World->RealTimeSeconds = 2.0;
	TestEqual(TEXT("The next world step uses the current player dilation"), Time->GetTimeSeconds(ETerTimeBasis::Player), 1.5);
	TestTrue(TEXT("Player time advances while hit stop is active"), First->GetMesh()->bPauseAnims);
	Time->CancelHitStop(First);
	World->RealTimeSeconds = 5.0;
	TestEqual(TEXT("Frozen world time stops the player clock"), Time->GetTimeSeconds(ETerTimeBasis::Player), 1.5);
	TestEqual(TEXT("Real time advances independently"), Time->GetTimeSeconds(ETerTimeBasis::Real), 5.0);
	TestEqual(TEXT("World time is returned without player scaling"), Time->GetTimeSeconds(ETerTimeBasis::World), 0.5);
	First->CustomTimeDilation = 0.0f;
	World->TimeSeconds = 0.75;
	TestEqual(TEXT("Zero player dilation stops the clock"), Time->GetTimeSeconds(ETerTimeBasis::Player), 1.5);
	Time->SetTimePlayer(nullptr);
	TestFalse(TEXT("No source stops clock ticking"), Time->IsTickable());
	World->TimeSeconds = 100.0;
	TestEqual(TEXT("Unpossessed gap retains accumulated time"), Time->GetTimeSeconds(ETerTimeBasis::Player), 1.5);
	Time->SetTimePlayer(Second);
	World->TimeSeconds = 100.25;
	Time->SetTimePlayer(Second);
	TestEqual(TEXT("Same source does not lose elapsed time"), Time->GetTimeSeconds(ETerTimeBasis::Player), 2.0);
	World->TimeSeconds = 100.5;
	First->CustomTimeDilation = 1.0f;
	Time->SetTimePlayer(First);
	TestEqual(TEXT("Source change accounts for old source first"), Time->GetTimeSeconds(ETerTimeBasis::Player), 2.5);
	World->TimeSeconds = 101.0;
	TestEqual(TEXT("New source continues the shared timeline"), Time->GetTimeSeconds(ETerTimeBasis::Player), 3.0);
	if (!TestTrue(TEXT("Tracked player can be destroyed"), First->Destroy())) return false;
	TestFalse(TEXT("Destroyed source does not retain tick"), Time->IsTickable());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlayerClockSlowMotionTest,
	"Ter.TimeControl.PlayerClockSlowMotion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerPlayerClockSlowMotionTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	auto* Time = World->GetSubsystem<UTerTimeControlSubsystem>();
	AActor* Player = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Time control subsystem"), Time) || !TestNotNull(TEXT("Player"), Player)) return false;
	World->TimeSeconds = 100.0;
	World->RealTimeSeconds = 200.0;
	Time->SetTimePlayer(Player);
	World->TimeSeconds = 101.0;
	World->RealTimeSeconds = 201.0;
	FRichCurve Curve;
	Curve.AddKey(0.0f, 0.25f);
	Curve.AddKey(1.0f, 0.25f);
	const FGuid Handle = Time->RequestSlowMotion(Curve, 10.0f, 0, Player);
	TestEqual(TEXT("Elapsed time uses the dilation before the slow-motion request"), Time->GetTimeSeconds(ETerTimeBasis::Player), 1.0);
	TestEqual(TEXT("Existing full-speed player compensation is preserved"), Player->CustomTimeDilation, 4.0f);
	World->TimeSeconds = 101.25;
	World->RealTimeSeconds = 202.0;
	TestEqual(TEXT("Compensated slow motion advances player time normally"), Time->GetTimeSeconds(ETerTimeBasis::Player), 2.0);
	World->TimeSeconds = 101.5;
	World->RealTimeSeconds = 203.0;
	Time->CancelSlowMotion(Handle);
	TestEqual(TEXT("Cancellation counts elapsed time before restoring dilation"), Time->GetTimeSeconds(ETerTimeBasis::Player), 3.0);
	TestEqual(TEXT("Cancellation restores the original player dilation"), Player->CustomTimeDilation, 1.0f);
	World->TimeSeconds = 102.5;
	TestEqual(TEXT("The player clock continues after slow motion ends"), Time->GetTimeSeconds(ETerTimeBasis::Player), 4.0);
	Time->SetTimePlayer(nullptr);
	TestFalse(TEXT("No requests remain after cleanup"), Time->IsTickable());
	return true;
}

#endif
