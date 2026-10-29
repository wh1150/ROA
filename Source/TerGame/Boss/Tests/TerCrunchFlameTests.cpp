#if WITH_DEV_AUTOMATION_TESTS
#include "Boss/Crunch/TerCrunchBossCharacter.h"
#include "Boss/TerBossAttributeSet.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerCrunchFlameGateTest, "Ter.VFX.CrunchFlameGate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerCrunchFlameGateTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ACrunchBossCharacter* Boss = World->SpawnActor<ACrunchBossCharacter>();
	Boss->Attributes->InitMaxHealth(100.0f);
	Boss->Attributes->InitHealth(51.0f);
	TestFalse(TEXT("Above half health has no flame"), Boss->IsFlamePunchActive());
	Boss->Attributes->InitHealth(50.0f);
	TestTrue(TEXT("Exact half health activates flame"), Boss->IsFlamePunchActive());
	Boss->Attributes->InitHealth(20.0f);
	TestTrue(TEXT("Below half health retains flame"), Boss->IsFlamePunchActive());
	Boss->bEnableFlamePunch = false;
	TestFalse(TEXT("Option overrides low health"), Boss->IsFlamePunchActive());
	Boss->bEnableFlamePunch = true;
	Boss->FlamePunchHealthThreshold = 0.1f;
	TestFalse(TEXT("Authored threshold is respected"), Boss->IsFlamePunchActive());
	Boss->Attributes->InitHealth(0.0f);
	TestFalse(TEXT("Dead boss cannot start flame"), Boss->IsFlamePunchActive());
	Boss->Attributes->InitMaxHealth(0.0f);
	TestFalse(TEXT("Uninitialized maximum health cannot activate"), Boss->IsFlamePunchActive());
	World->DestroyWorld(false);
	return true;
}
#endif
