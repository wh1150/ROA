#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/TerTimedGameplayEffect.h"
#include "AbilitySystemComponent.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

namespace TerTimedGameplayEffectTests
{
	UWorld* CreateTestWorld(FAutomationTestBase& Test)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		Test.TestNotNull(TEXT("Test world"), World);
		return World;
	}

	void DestroyTestWorld(UWorld* World)
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTimeControlTimersTest,
	"Ter.TimeControl.Timers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTimeControlTimersTest::RunTest(const FString& Parameters)
{
	UWorld* World = TerTimedGameplayEffectTests::CreateTestWorld(*this);
	if (!World) return false;
	ON_SCOPE_EXIT { TerTimedGameplayEffectTests::DestroyTestWorld(World); };
	auto* Time = World->GetSubsystem<UTerTimeControlSubsystem>();
	AActor* Player = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Time control subsystem"), Time) || !TestNotNull(TEXT("Player"), Player)) return false;
	Time->SetTimePlayer(Player);
	Player->CustomTimeDilation = 4.0f;

	int32 WorldFired = 0, PlayerFired = 0, RealFired = 0, ClearedFired = 0;
	Time->SetTimer(ETerTimeBasis::World, 1.0f, FSimpleDelegate::CreateLambda([&] { ++WorldFired; }));
	const FGuid PlayerTimer = Time->SetTimer(ETerTimeBasis::Player, 2.0f, FSimpleDelegate::CreateLambda([&] { ++PlayerFired; }));
	Time->SetTimer(ETerTimeBasis::Real, 1.0f, FSimpleDelegate::CreateLambda([&] { ++RealFired; }));
	const FGuid Cleared = Time->SetTimer(ETerTimeBasis::World, 0.1f, FSimpleDelegate::CreateLambda([&] { ++ClearedFired; }));
	TestTrue(TEXT("Pending timers keep the subsystem ticking"), Time->IsTickable());
	Time->ClearTimer(Cleared);

	World->TimeSeconds = 0.25;
	Time->Tick(0.0f);
	TestEqual(TEXT("Player timer uses player dilation (0.25 world = 1 player)"), PlayerFired, 0);
	TestEqual(TEXT("Remaining player time"), Time->GetTimerRemaining(PlayerTimer), 1.0f);
	TestTrue(TEXT("Restart extends from now"), Time->RestartTimer(PlayerTimer, 2.0f));
	World->TimeSeconds = 0.5;
	Time->Tick(0.0f);
	TestEqual(TEXT("Restarted player timer has not expired"), PlayerFired, 0);
	World->TimeSeconds = 0.75;
	Time->Tick(0.0f);
	TestEqual(TEXT("Player timer fires after 2 player seconds from restart"), PlayerFired, 1);
	TestEqual(TEXT("World timer waits for world time"), WorldFired, 0);
	TestEqual(TEXT("Real timer waits for real time"), RealFired, 0);

	World->TimeSeconds = 1.0;
	World->RealTimeSeconds = 1.0;
	Time->Tick(0.0f);
	TestEqual(TEXT("World timer fires once"), WorldFired, 1);
	TestEqual(TEXT("Real timer fires once"), RealFired, 1);
	TestEqual(TEXT("Cleared timer never fires"), ClearedFired, 0);
	TestEqual(TEXT("Fired timer has no remaining time"), Time->GetTimerRemaining(PlayerTimer), -1.0f);
	TestFalse(TEXT("Fired timer cannot restart"), Time->RestartTimer(PlayerTimer, 1.0f));
	Time->SetTimePlayer(nullptr);
	TestFalse(TEXT("No timers or player stops ticking"), Time->IsTickable());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerTimedGameplayEffectTest,
	"Ter.TimeControl.TimedGameplayEffect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerTimedGameplayEffectTest::RunTest(const FString& Parameters)
{
	UWorld* World = TerTimedGameplayEffectTests::CreateTestWorld(*this);
	if (!World) return false;
	ON_SCOPE_EXIT { TerTimedGameplayEffectTests::DestroyTestWorld(World); };
	auto* Time = World->GetSubsystem<UTerTimeControlSubsystem>();
	AActor* Player = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("Time control subsystem"), Time) || !TestNotNull(TEXT("Player"), Player)) return false;
	auto* AbilitySystem = NewObject<UAbilitySystemComponent>(Player);
	AbilitySystem->RegisterComponent();
	AbilitySystem->InitAbilityActorInfo(Player, Player);
	Time->SetTimePlayer(Player);
	Player->CustomTimeDilation = 2.0f;

	auto* Effect = NewObject<UTerTimedGameplayEffect>(GetTransientPackage());
	Effect->Duration = {1.0f, ETerTimeBasis::Player};
	const FGameplayEffectSpec Spec(Effect, AbilitySystem->MakeEffectContext(), 1.0f);
	const FActiveGameplayEffectHandle Fixed = AbilitySystem->ApplyGameplayEffectSpecToSelf(Spec);
	FGameplayEffectSpec OverrideSpec(Effect, AbilitySystem->MakeEffectContext(), 1.0f);
	OverrideSpec.SetSetByCallerMagnitude(TerTimeTags::Data_Duration, 3.0f);
	const FActiveGameplayEffectHandle Overridden = AbilitySystem->ApplyGameplayEffectSpecToSelf(OverrideSpec);
	if (!TestTrue(TEXT("Timed effects apply"), Fixed.IsValid() && Overridden.IsValid())) return false;
	TestEqual(TEXT("GAS keeps the effect infinite"), AbilitySystem->GetActiveGameplayEffect(Fixed)->GetDuration(),
		static_cast<float>(FGameplayEffectConstants::INFINITE_DURATION));
	TestEqual(TEXT("Ter remaining time is on the player clock"), UTerTimedGameplayEffect::GetTimeRemaining(Player, Fixed), 1.0f);

	World->TimeSeconds = 0.5; // 1 player second
	Time->Tick(0.0f);
	TestNull(TEXT("Fixed duration expires on the player clock"), AbilitySystem->GetActiveGameplayEffect(Fixed));
	TestNotNull(TEXT("SetByCaller duration overrides the default"), AbilitySystem->GetActiveGameplayEffect(Overridden));
	TestTrue(TEXT("Restart works on the active effect"), UTerTimedGameplayEffect::RestartDuration(Player, Overridden, 3.0f));

	AbilitySystem->RemoveActiveGameplayEffect(Overridden);
	TestEqual(TEXT("Early removal clears the Ter timer"), UTerTimedGameplayEffect::GetTimeRemaining(Player, Overridden), -1.0f);
	Time->SetTimePlayer(nullptr);
	TestFalse(TEXT("No timers remain after removal"), Time->IsTickable());
	return true;
}

#endif
