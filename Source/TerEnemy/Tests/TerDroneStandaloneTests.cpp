#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerStrafeDrone.h"
#include "Common/TerDroneStandaloneComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneStandaloneTest, "Ter.Drone.Standalone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneStandaloneTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	ATerStrafeDrone* Drone = World->SpawnActor<ATerStrafeDrone>();
	Drone->SetActorLocation(FVector(0.0, 0.0, 500.0));
	Drone->SetActorRotation(FRotator::ZeroRotator);
	Drone->SetState(ETerStrafeDroneState::Holding);
	UTerDroneStandaloneComponent* Brain = Drone->Standalone;
	if (!TestNotNull(TEXT("Every drone carries the standalone behaviour"), Brain)) return false;
	TestFalse(TEXT("It stays off until a placed drone starts it"), Brain->IsComponentTickEnabled());
	Brain->StartStandalone();
	TestTrue(TEXT("A placed drone starts patrolling around where it was placed"), Brain->IsComponentTickEnabled() && Brain->Home.Equals(Drone->GetActorLocation()));

	// 순찰: 목표 지점을 일정 속도로 끌고 가며, 지점은 순찰 반경 안이다.
	Brain->PatrolWaitUntil = 0.0f;
	for (int32 Index = 0; Index < 20; ++Index)
	{
		Brain->PickPatrolPoint();
		TestTrue(TEXT("Patrol points stay inside the patrol area"),
			FVector::Dist2D(Brain->PatrolGoal, Brain->Home) <= Brain->PatrolRadius + 0.1 && FMath::Abs(Brain->PatrolGoal.Z - Brain->Home.Z) <= Brain->PatrolHeightRange + 0.1);
	}
	const FVector CarrotBefore = Brain->PatrolCarrot;
	Brain->TickPatrol(*Drone, 0.1f);
	TestTrue(TEXT("The patrol goal is approached at patrol speed instead of a dash"),
		FVector::Dist(CarrotBefore, Brain->PatrolCarrot) <= Brain->PatrolSpeed * 0.1f + 0.1f && Drone->HoldPoint.Equals(Brain->PatrolCarrot));

	// 감지: 앞쪽 시야 안이고 가려지지 않아야 보인다.
	auto SpawnCharacter = [World](const FVector& Location)
	{
		APawn* Pawn = World->SpawnActor<APawn>();
		USceneComponent* Root = NewObject<USceneComponent>(Pawn);
		Pawn->SetRootComponent(Root);
		Root->RegisterComponent();
		Pawn->SetActorLocation(Location);
		return Pawn;
	};
	APawn* Front = SpawnCharacter(FVector(1500.0, 200.0, 100.0));
	APawn* Behind = SpawnCharacter(FVector(-1500.0, 0.0, 100.0));
	APawn* Far = SpawnCharacter(FVector(Brain->SightRadius + 500.0, 0.0, 500.0));
	TestTrue(TEXT("A character in front within range is spotted"), Brain->CanSee(*Drone, *Front, true));
	TestFalse(TEXT("A character behind the drone is not spotted while patrolling"), Brain->CanSee(*Drone, *Behind, true));
	TestTrue(TEXT("Once fighting the drone keeps tracking a target behind it"), Brain->CanSee(*Drone, *Behind, false));
	TestFalse(TEXT("A character beyond sight range is not spotted"), Brain->CanSee(*Drone, *Far, true));
	AActor* Wall = World->SpawnActor<AActor>();
	UBoxComponent* WallBox = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(WallBox);
	WallBox->SetBoxExtent(FVector(20.0, 2000.0, 2000.0));
	WallBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	WallBox->SetCollisionResponseToAllChannels(ECR_Block);
	WallBox->RegisterComponent();
	WallBox->SetWorldLocation(FVector(700.0, 0.0, 0.0));
	TestFalse(TEXT("A character behind a wall is not spotted"), Brain->CanSee(*Drone, *Front, true));
	Wall->Destroy();

	// 전투: 대상 주위 일정 거리에 자리 잡고, 기총소사 → 조준사격 순서로 공격한다.
	Brain->Engage(*Drone, Front);
	Brain->TickCombat(*Drone, *Front);
	TestTrue(TEXT("The drone holds position at the engage distance from the target"),
		FMath::IsNearlyEqual(FVector::Dist(Drone->HoldPoint, Front->GetActorLocation()), Brain->EngageDistance, 1.0)
		&& Drone->HoldPoint.Z > Front->GetActorLocation().Z);
	TestTrue(TEXT("It does not strafe before the opening delay"), Drone->IsAvailableForStrafe());
	Brain->NextAttackTime = 0.0f;
	Brain->TickCombat(*Drone, *Front);
	TestTrue(TEXT("Then it strafes the target (and can be ridden on the way down)"), Drone->GetState() == ETerStrafeDroneState::Strafing);
	Drone->SetState(ETerStrafeDroneState::Holding);
	Brain->TickCombat(*Drone, *Front);
	TestTrue(TEXT("After the strafe it waits for the aimed attack"), Brain->Attack == UTerDroneStandaloneComponent::EAttack::WaitAimed);
	Brain->Disengage(*Drone);
	TestFalse(TEXT("Losing the target returns the drone to patrol"), Brain->Target.IsValid());
	return true;
}

#endif
