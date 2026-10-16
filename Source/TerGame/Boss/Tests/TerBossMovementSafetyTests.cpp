#if WITH_DEV_AUTOMATION_TESTS

#include "Boss/TerBossMovementSafety.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossCapsuleClearanceTest, "Ter.Boss.MovementSafety.CapsuleClearance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossCapsuleClearanceTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false)
		.CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	ACharacter* Character = World->SpawnActor<ACharacter>();
	Character->GetCapsuleComponent()->SetCapsuleSize(100.0f, 180.0f);
	const FVector Start(0, 0, 200);
	const FVector End(600, 0, 200);
	TestTrue(TEXT("Open corridor is allowed"), BossMovementSafety::ClearSegment(Character, Start, End));
	AActor* Obstacle = World->SpawnActor<AActor>();
	UBoxComponent* Box = NewObject<UBoxComponent>(Obstacle);
	Obstacle->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(10, 50, 300));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionObjectType(ECC_WorldStatic);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->RegisterComponent();
	Box->SetWorldLocation(FVector(300, 120, 200));
	TestFalse(TEXT("Boss capsule catches a protrusion missed by a center line"), BossMovementSafety::ClearSegment(Character, Start, End));
	Box->SetWorldLocation(FVector(300, 170, 200));
	TestTrue(TEXT("A protrusion outside the capsule is allowed"), BossMovementSafety::ClearSegment(Character, Start, End));
	Box->SetBoxExtent(FVector(1000, 1000, 10));
	Box->SetWorldLocation(FVector(300, 0, 350));
	TestFalse(TEXT("A low ceiling blocks the full capsule"), BossMovementSafety::ClearSegment(Character, Start, End));
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	TestTrue(TEXT("Nonblocking trigger geometry does not reject movement"), BossMovementSafety::ClearSegment(Character, Start, End));
	World->DestroyWorld(false);
	return true;
}

#endif
