#if WITH_DEV_AUTOMATION_TESTS

#include "Common/TerDroneSquadComponent.h"
#include "Character/TerStrafeDrone.h"
#include "Player/Abilities/TerGameplayAbility_RideDrone.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NiagaraComponent.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneSquadTest, "Ter.Drone.Squad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneSquadTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	const auto MakeActor = [World](const FVector& Location)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(Actor);
		Actor->SetRootComponent(Root);
		Root->RegisterComponent();
		Actor->SetActorLocation(Location);
		return Actor;
	};
	AActor* Carrier = MakeActor(FVector(-500, 0, 300));
	AActor* Target = MakeActor(FVector::ZeroVector);
	UTerDroneSquadComponent* Squad = NewObject<UTerDroneSquadComponent>(Carrier);
	Carrier->AddInstanceComponent(Squad);
	Squad->RegisterComponent();
	Squad->DroneClass = LoadClass<ATerStrafeDrone>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Blueprint/BP_Drone02.BP_Drone02_C"));
	if (!TestNotNull(TEXT("Squad uses Blueprint-authored drone assets"), Squad->DroneClass.Get())) return false;
	const TSubclassOf<UTerGameplayAbility_RideDrone> RideAbility = Squad->DroneClass->GetDefaultObject<ATerStrafeDrone>()->GetRideAbilityClass();
	if (!TestNotNull(TEXT("Drone Blueprint references its ride ability"), RideAbility.Get())) return false;
	TestTrue(TEXT("Ride ability is authored as a Blueprint"), RideAbility->HasAnyClassFlags(CLASS_CompiledFromBlueprint));
	TestEqual(TEXT("Ride ability preserves per-actor instancing"), RideAbility->GetDefaultObject<UTerGameplayAbility_RideDrone>()->GetInstancingPolicy(), EGameplayAbilityInstancingPolicy::InstancedPerActor);
	Squad->TotalDrones = -1;
	Squad->InitialAttackDelay = 0.0f;
	Squad->StartSquad(Target);
	TestEqual(TEXT("Unlimited stock remains supported"), Squad->RemainingDrones, -1);
	TestTrue(TEXT("The first attack is always a strafe"), Squad->AttackPhase == ETerDroneSquadAttackPhase::WaitingForStrafe);
	TestEqual(TEXT("Cross strafe defaults to 65 percent"), Squad->SecondStraferChance, 0.65f);
	USkeletalMesh* BodyMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Mesh/SK_Drone02"));
	USkeletalMesh* GunMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Mesh/SK_Drone02_Minigun"));
	for (int32 Index = 0; Index < 5; ++Index)
	{
		ATerStrafeDrone* Drone = Squad->AcquireDrone();
		if (!TestNotNull(TEXT("Drone acquired"), Drone)) return false;
		Drone->CachedDroneMesh = NewObject<USkeletalMeshComponent>(Drone);
		Drone->CachedDroneMesh->SetSkeletalMesh(BodyMesh);
		Drone->CachedMinigunMesh = NewObject<USkeletalMeshComponent>(Drone);
		Drone->CachedMinigunMesh->SetSkeletalMesh(GunMesh);
		Drone->InitializeAimScan();
		Drone->SetFocusTarget(Target);
		Drone->SetState(ETerStrafeDroneState::Holding);
		Squad->DroneSlots[Index] = Index;
	}
	TestTrue(TEXT("Aimed attack muzzle is available"), Squad->Drones[0]->CachedMinigunMesh->DoesSocketExist(TEXT("Muzzle")));
	Squad->UpdateFormation(0.0f);
	TestEqual(TEXT("Formation is split three to two"), Squad->CountSide(0, nullptr), 3);
	TestEqual(TEXT("Other half has two drones"), Squad->CountSide(1, nullptr), 2);
	TArray<FVector> NearGoals;
	int32 Upper = 0;
	for (int32 Index = 0; Index < 5; ++Index)
	{
		const FVector Point = Squad->Drones[Index]->HoldPoint;
		NearGoals.Add(Point);
		TestTrue(TEXT("All slots are on the same player-centered sphere"), FMath::IsNearlyEqual(Point.Size(), static_cast<double>(Squad->FormationRadius), 0.001));
		Upper += Point.Z > Squad->FormationRadius * 0.25f ? 1 : 0;
	}
	TestEqual(TEXT("Initial silhouette has three upper and two lower slots"), Upper, 3);
	Carrier->SetActorLocation(FVector(-6000, 0, 300));
	Squad->UpdateFormation(0.0f);
	for (int32 Index = 0; Index < 5; ++Index)
		TestTrue(TEXT("A distant carrier does not move the formation goals"), NearGoals[Index].Equals(Squad->Drones[Index]->HoldPoint, 0.001));
	const FVector PlayerMove(1000, 250, 100);
	Target->SetActorLocation(PlayerMove);
	Squad->UpdateFormation(0.0f);
	for (int32 Index = 0; Index < 5; ++Index)
		TestTrue(TEXT("Goals follow player movement immediately"), (NearGoals[Index] + PlayerMove).Equals(Squad->Drones[Index]->HoldPoint, 0.001));
	Target->SetActorLocation(FVector::ZeroVector);
	Squad->UpdateFormation(0.0f);
	for (ATerStrafeDrone* Drone : Squad->Drones) Drone->SetActorLocation(Drone->HoldPoint);

	TSet<int32> Selected;
	for (int32 Sample = 0; Sample < 200; ++Sample) Selected.Add(Squad->FindStrafeCandidate(0));
	TestEqual(TEXT("Random selection reaches all three drones on the majority side"), Selected.Num(), 3);
	TestTrue(TEXT("Selection stays on the three-drone side"), Selected.Contains(0) && Selected.Contains(2) && Selected.Contains(4));

	// Deliberately scramble array order versus spatial order: outer must not leapfrog its neighbor.
	Squad->DroneSlots = {4, 1, 0, 3, 2};
	TestTrue(TEXT("Inner drone starts strafing"), Squad->StartStrafe(2, Target));
	ATerStrafeDrone* WarningDrone = Squad->Drones[2];
	TestTrue(TEXT("Strafe telegraph activates its flash"), WarningDrone->StrafeWarning->IsActive());
	TestEqual(TEXT("Flash plays once within 0.4 seconds"), WarningDrone->StrafeWarning->GetCustomTimeDilation(), 2.5f);
	WarningDrone->Tick(WarningDrone->StrafeWarningDuration);
	TestFalse(TEXT("Flash ends before the attack without changing strafe state"), WarningDrone->StrafeWarning->IsActive());
	TestTrue(TEXT("Ending the flash keeps the strafe running"), WarningDrone->GetState() == ETerStrafeDroneState::Strafing);
	Squad->UpdateFormation(0.0f);
	TestEqual(TEXT("Middle neighbor fills the inner vacancy"), Squad->DroneSlots[4], 0);
	TestEqual(TEXT("Outer neighbor advances exactly one slot"), Squad->DroneSlots[0], 2);
	TestEqual(TEXT("Attacker reserves the opposite tail"), Squad->DroneSlots[2], 5);
	TestTrue(TEXT("Neighbor goals update in the same formation pass"), Squad->Drones[4]->HoldPoint.Equals(Squad->GetFormationPoint(0, Target->GetActorLocation())) && Squad->Drones[0]->HoldPoint.Equals(Squad->GetFormationPoint(2, Target->GetActorLocation())));

	for (int32 Index = 0; Index < 5; ++Index)
	{
		Squad->Drones[Index]->SetState(ETerStrafeDroneState::Holding);
		TestFalse(TEXT("Returning to formation clears the warning"), Squad->Drones[Index]->StrafeWarning->IsActive());
		Squad->DroneSlots[Index] = Index;
		Squad->Drones[Index]->SetActorLocation(Squad->GetFormationPoint(Index, Target->GetActorLocation()));
	}
	Squad->SecondStraferChance = 1.0f;
	Squad->UpdateAttackPattern();
	TestTrue(TEXT("First wave starts as strafing, never aimed fire"), Squad->AttackPhase == ETerDroneSquadAttackPhase::Strafing && !Squad->AimedAttacker.IsValid());
	TestTrue(TEXT("Cross strafe reserves a second drone"), Squad->PendingStrafeDrone.IsValid());
	const int32 PendingIndex = Squad->Drones.Find(Squad->PendingStrafeDrone.Get());
	TestTrue(TEXT("Second drone comes from the opposite original side"), PendingIndex == 1 || PendingIndex == 3);
	Squad->PendingStrafeTime = World->GetTimeSeconds() - 0.1f;
	Squad->UpdateAttackPattern();
	int32 Strafers = 0;
	for (ATerStrafeDrone* Drone : Squad->Drones) Strafers += Drone->GetState() == ETerStrafeDroneState::Strafing ? 1 : 0;
	TestEqual(TEXT("Cross wave has exactly two strafers"), Strafers, 2);
	for (ATerStrafeDrone* Drone : Squad->Drones)
		if (Drone->GetState() == ETerStrafeDroneState::Strafing) Drone->SetState(ETerStrafeDroneState::Recovering);
	Squad->UpdateAttackPattern();
	TestTrue(TEXT("Strafing ends before the aimed gap begins"), Squad->AttackPhase == ETerDroneSquadAttackPhase::WaitingForAimedAttack);
	TestEqual(TEXT("Aimed gap is exactly one second"), Squad->NextAttackTime - World->GetTimeSeconds(), 1.0);
	Squad->UpdateAttackPattern();
	TestFalse(TEXT("Aimed fire cannot start inside the gap"), Squad->AimedAttacker.IsValid());
	Squad->NextAttackTime = World->GetTimeSeconds() - 0.1f;
	Squad->UpdateAttackPattern();
	if (!TestTrue(TEXT("Aimed fire follows the strafe wave"), Squad->AttackPhase == ETerDroneSquadAttackPhase::AimedAttack && Squad->AimedAttacker.IsValid())) return false;
	TestFalse(TEXT("Aimed fire does not play the strafe warning"), Squad->AimedAttacker->StrafeWarning->IsActive());
	Squad->AimedAttacker->FinishAimedAttack();
	Squad->UpdateAttackPattern();
	TestTrue(TEXT("Aimed fire returns to the strafe phase"), Squad->AttackPhase == ETerDroneSquadAttackPhase::WaitingForStrafe);
	TestEqual(TEXT("Next strafe gap is exactly two seconds"), Squad->NextAttackTime - World->GetTimeSeconds(), 2.0);
	Squad->UpdateAttackPattern();
	TestTrue(TEXT("No new strafe starts inside the two-second gap"), Squad->AttackPhase == ETerDroneSquadAttackPhase::WaitingForStrafe);

	Squad->SecondStraferChance = 0.0f;
	Squad->NextAttackTime = World->GetTimeSeconds() - 0.1f;
	Squad->UpdateAttackPattern();
	TestFalse(TEXT("Single-strafe branch does not reserve a second drone"), Squad->PendingStrafeDrone.IsValid());
	for (ATerStrafeDrone* Drone : Squad->Drones)
	{
		if (Drone->GetState() == ETerStrafeDroneState::Strafing)
		{
			Drone->SetState(ETerStrafeDroneState::Startled);
			Squad->HandleDroneDowned(Drone);
		}
	}
	Squad->UpdateAttackPattern();
	TestTrue(TEXT("Interrupted strafing still advances the pattern"), Squad->AttackPhase == ETerDroneSquadAttackPhase::WaitingForAimedAttack);
	for (int32 Index = 0; Index < 5; ++Index)
		if (Squad->Drones[Index]->GetState() == ETerStrafeDroneState::Startled) TestEqual(TEXT("Mounted/downed drone releases its slot"), Squad->DroneSlots[Index], INDEX_NONE);

	ATerStrafeDrone* Mover = Squad->Drones[0];
	Mover->FloatAmplitude = FVector::ZeroVector;
	Mover->SetActorLocation(FVector(-3000, 0, 500));
	Mover->SetHoldPoint(FVector(-1000, 0, 500));
	Mover->SetAvoidSphere(FVector::ZeroVector, 0.0f, FVector::ForwardVector);
	Mover->Velocity = FVector::ZeroVector;
	Mover->TickHold(0.5f);
	TestTrue(TEXT("Drone accelerates toward its unchanged top speed"), Mover->Velocity.Size() > 100.0 && Mover->Velocity.Size() < 1200.0);
	Mover->SetHoldPoint(Mover->GetActorLocation(), FVector(600, 0, 0));
	Mover->Velocity = FVector::ZeroVector;
	Mover->SmoothedHoldVelocity = FVector::ZeroVector;
	Mover->TickHold(0.5f);
	TestTrue(TEXT("Player velocity is followed gradually, not copied immediately"), Mover->Velocity.X > 0.0 && Mover->Velocity.X < 600.0);
	const auto PrepareMover = [](ATerStrafeDrone* Drone, const float Response)
	{
		Drone->FloatAmplitude = FVector::ZeroVector;
		Drone->HoldResponseScale = Response;
		Drone->Velocity = FVector::ZeroVector;
		Drone->SmoothedHoldVelocity = FVector::ZeroVector;
		Drone->SetActorLocation(FVector(0, 0, 500));
		Drone->SetHoldPoint(FVector(100000, 0, 500));
		Drone->SetAvoidSphere(FVector::ZeroVector, 0.0f, FVector::ForwardVector);
	};
	ATerStrafeDrone* Slow = Squad->Drones[1];
	PrepareMover(Slow, 0.45f);
	PrepareMover(Mover, 0.85f);
	Slow->TickHold(1.0f / 60.0f);
	Mover->TickHold(1.0f / 60.0f);
	TestTrue(TEXT("Different drones trail the same goal with different response speeds"), Slow->Velocity.Size() < Mover->Velocity.Size());
	for (int32 Step = 0; Step < 600; ++Step)
	{
		Slow->TickHold(1.0f / 60.0f);
		Mover->TickHold(1.0f / 60.0f);
	}
	TestTrue(TEXT("Slow response preserves the 1200cm/s speed limit"), FMath::IsNearlyEqual(Slow->Velocity.Size(), 1200.0, 1.0));
	TestTrue(TEXT("Fast response preserves the same speed limit"), FMath::IsNearlyEqual(Mover->Velocity.Size(), 1200.0, 1.0));
	PrepareMover(Mover, 0.85f);
	for (int32 Step = 0; Step < 60; ++Step) Mover->TickHold(1.0f / 60.0f);
	const FVector At60Fps = Mover->Velocity;
	PrepareMover(Mover, 0.85f);
	for (int32 Step = 0; Step < 30; ++Step) Mover->TickHold(1.0f / 30.0f);
	TestTrue(TEXT("Response does not change with render frame rate"), At60Fps.Equals(Mover->Velocity, 0.05));
	Mover->SetAvoidSphere(FVector::ZeroVector, 386.0f, FVector::ForwardVector);
	TestTrue(TEXT("A distant sphere no longer drags drones toward its front"), Mover->AvoidSphere(FVector(-5000, 0, 0), FVector(-600, 0, 0), 1000.0).Equals(FVector(-600, 0, 0), 0.001));
	return true;
}

#endif
