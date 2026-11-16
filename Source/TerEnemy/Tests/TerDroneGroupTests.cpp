#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerStrafeDrone.h"
#include "Common/TerDroneGroup.h"
#include "Common/TerDroneStandaloneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneGroupTest, "Ter.Drone.Group",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneGroupTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	ATerDroneGroup* Group = World->SpawnActor<ATerDroneGroup>(FVector(0.0, 0.0, 600.0), FRotator::ZeroRotator);
	Group->DroneClass = ATerStrafeDrone::StaticClass();
	Group->DroneCount = 3;
	Group->SpawnDrones();
	TArray<ATerStrafeDrone*> Drones;
	for (const TWeakObjectPtr<ATerStrafeDrone>& Member : Group->Members) if (Member.IsValid()) Drones.Add(Member.Get());
	if (!TestEqual(TEXT("The group summons its drones"), Drones.Num(), 3)) return false;
	for (ATerStrafeDrone* Drone : Drones)
	{
		Drone->SetState(ETerStrafeDroneState::Holding);
		const UTerDroneStandaloneComponent* Brain = Drone->Standalone;
		TestTrue(TEXT("Drones start inside the group area and belong to the group"),
			Drone->GetOwner() == Group && FVector::Dist2D(Drone->GetActorLocation(), Group->GetActorLocation()) <= Group->PatrolRadius);
		TestTrue(TEXT("Each drone patrols the shared group area"),
			Brain->Group.Get() == Group && Brain->Home.Equals(Group->GetActorLocation()) && Brain->PatrolRadius == Group->PatrolRadius);
	}

	// 한 대가 보면 무리 전체가 그 대상에게 모인다.
	APawn* Player = World->SpawnActor<APawn>();
	USceneComponent* Root = NewObject<USceneComponent>(Player);
	Player->SetRootComponent(Root);
	Root->RegisterComponent();
	Player->SetActorLocation(FVector(3000.0, 0.0, 100.0));
	Group->ReportSighting(Player);
	TestTrue(TEXT("One sighting puts the whole group into combat"),
		!Drones.ContainsByPredicate([Player](const ATerStrafeDrone* Drone) { return Drone->Standalone->Target.Get() != Player; }));

	// 대상 둘레에 서로 다른 방향으로 나눠 선다.
	const FVector A = Group->GetSlotDirection(Drones[0]), B = Group->GetSlotDirection(Drones[1]), C = Group->GetSlotDirection(Drones[2]);
	const double Spacing = FMath::Cos(FMath::DegreesToRadians(Group->SlotSpacing));
	TestTrue(TEXT("Group members spread around the target instead of stacking"),
		FMath::IsNearlyEqual(FVector::DotProduct(A, B), Spacing, 1e-3) && FMath::IsNearlyEqual(FVector::DotProduct(B, C), Spacing, 1e-3));
	TestTrue(TEXT("The fan faces the target from the group's side"), FVector::DotProduct(B, (Group->GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D()) > 0.99);

	// 동시에 공격하는 수와 간격을 무리가 정한다.
	TestTrue(TEXT("The first attacker gets a turn"), Group->TryAcquireAttack(Drones[0]));
	Drones[0]->SetState(ETerStrafeDroneState::Strafing);
	TestFalse(TEXT("Attacks do not start in the same instant"), Group->TryAcquireAttack(Drones[1]));
	Group->LastAttackTime = -100.0f;
	TestTrue(TEXT("A second drone may join after the gap"), Group->TryAcquireAttack(Drones[1]));
	Drones[1]->SetState(ETerStrafeDroneState::AimCharging);
	Group->LastAttackTime = -100.0f;
	TestFalse(TEXT("No more than the allowed number attack at once"), Group->TryAcquireAttack(Drones[2]));
	Drones[0]->SetState(ETerStrafeDroneState::Startled);
	Group->LastAttackTime = -100.0f;
	TestTrue(TEXT("A drone taken out of the fight (ridden) frees its turn"), Group->TryAcquireAttack(Drones[2]));

	// 아무도 못 본 채 시간이 지나면 다 같이 순찰로 돌아간다.
	Group->LastSeenTime = -Group->LoseSightTime - 1.0f;
	Group->Tick(0.2f);
	TestFalse(TEXT("The group gives up together"), Group->Target.IsValid());
	TestTrue(TEXT("Every member returns to patrol"),
		!Drones.ContainsByPredicate([](const ATerStrafeDrone* Drone) { return Drone->Standalone->Target.IsValid(); }));
	return true;
}

#endif
