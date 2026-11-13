#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerStrafeDrone.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneStrafeTrackingTest, "Ter.Drone.StrafeTracking",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneStrafeTrackingTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	ATargetPoint* Target = World->SpawnActor<ATargetPoint>();
	ATerStrafeDrone* Drone = World->SpawnActor<ATerStrafeDrone>();
	Drone->SetActorLocation(FVector(-1500.0, 0.0, 600.0));
	Drone->SetAvoidSphere(FVector(0.0, -1000.0, 0.0), 1.0f, FVector::ForwardVector);
	const FVector LockedPoint = Target->GetActorLocation();
	Drone->SetState(ETerStrafeDroneState::Holding);
	TestTrue(TEXT("Locked cross-strafe starts normally"), Drone->BeginStrafe(Target, &LockedPoint));
	Drone->BuildStrafePath();
	const TArray<FVector2D> OriginalPath = Drone->PathPoints;
	const FVector2D OriginalDirection = Drone->PathEndDir;
	const FVector Side(-OriginalDirection.Y, OriginalDirection.X, 0.0);
	constexpr float Delta = 1.0f / 60.0f;
	Drone->StateTime = Drone->StrafeTelegraphTime + Drone->WindUpTime + 0.01f;
	for (int32 Frame = 1; Frame <= 30; ++Frame)
	{
		Target->SetActorLocation(LockedPoint + Side * (300.0 * Frame * Delta));
		const double PreviousYaw = Drone->StrafeTrackingYaw;
		const FVector PreviousLocation = Drone->GetActorLocation();
		const FVector PreviousPathPoint = Drone->GetPathPoint(Drone->PathTravel);
		Drone->StateTime += Delta;
		Drone->TickStrafe(Delta);
		const FVector ActualStep = Drone->GetActorLocation() - PreviousLocation;
		const FVector NominalStep = Drone->GetPathPoint(Drone->PathTravel) - PreviousPathPoint;
		TestTrue(TEXT("Only a small heading adjustment is added to each curved path step"),
			FMath::Abs(FMath::FindDeltaAngleDegrees(NominalStep.Rotation().Yaw, ActualStep.Rotation().Yaw)) <= Drone->StrafeTrackingMaxAngle + 0.01);
		TestTrue(TEXT("Turn correction cannot change abruptly"), FMath::Abs(Drone->StrafeTrackingYaw - PreviousYaw) <= Drone->StrafeTrackingTurnRate * Delta + 0.001);
	}
	TestTrue(TEXT("Walking target gently changes the turn angle"), Drone->StrafeTrackingYaw > 0.0);
	TestTrue(TEXT("Fixed attack direction and authored path are preserved"), Drone->bStrafeTargetLocked && Drone->PathEndDir == OriginalDirection && Drone->PathPoints == OriginalPath);
	const FVector StoppedLocation = Drone->GetActorLocation();
	Drone->PathSpeed = 0.0;
	Drone->StrafeSpeed = 0.0;
	Drone->TickStrafe(Delta);
	TestTrue(TEXT("Aim correction never slides a stationary drone sideways"), Drone->GetActorLocation().Equals(StoppedLocation, 0.001));
	Target->SetActorLocation(LockedPoint + Side * 5000.0);
	const auto SetArrivalTime = [&](const double Seconds)
	{
		Drone->PathSpeed = 1200.0;
		// 시간에 따른 강도를 같은 곡률에서 비교한다. 경로 위치를 바꾸면 곡률 안전 제한도 함께 달라진다.
		Drone->PathTravel = Drone->PathTargetDistance * 0.2;
		Drone->AimLead = Drone->PathTargetDistance - Drone->PathTravel - Seconds * Drone->PathSpeed;
		Drone->StrafeTrackingYaw = 0.0;
		Drone->bStrafeTrackingFinished = false;
		Drone->bAimLocked = true;
	};
	SetArrivalTime(0.5);
	Drone->UpdateStrafeTracking(Delta);
	TestEqual(TEXT("Entry keeps its original angle before the BP lead time"), Drone->StrafeTrackingYaw, 0.0);
	SetArrivalTime(0.35);
	Drone->bAimLocked = false;
	Drone->UpdateStrafeTracking(Delta);
	TestEqual(TEXT("Windup cannot steer before firing locks the ground sweep"), Drone->StrafeTrackingYaw, 0.0);
	Drone->bAimLocked = true;
	Drone->UpdateStrafeTracking(Delta);
	const double EarlyCorrection = FMath::Abs(Drone->StrafeTrackingYaw);
	SetArrivalTime(0.1);
	Drone->UpdateStrafeTracking(Delta);
	TestTrue(TEXT("Late correction becomes stronger through the BP ramp"), EarlyCorrection > 0.0 && FMath::Abs(Drone->StrafeTrackingYaw) > EarlyCorrection);
	Drone->StrafeTrackingStartLeadTime = 0.05f;
	Drone->StrafeTrackingYaw = 0.0;
	Drone->UpdateStrafeTracking(Delta);
	TestEqual(TEXT("Changing the BP start time delays steering"), Drone->StrafeTrackingYaw, 0.0);
	Drone->StrafeTrackingStartLeadTime = 0.4f;
	SetArrivalTime(0.1);
	Drone->StrafeTrackingTurnRate = 10000.0f;
	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		const double PreviousYaw = Drone->StrafeTrackingYaw;
		const double ActualTurn = Drone->UpdateStrafeTracking(Delta);
		const double OriginalTurn = ActualTurn - FMath::DegreesToRadians(Drone->StrafeTrackingYaw - PreviousYaw) / Delta;
		TestTrue(TEXT("Even extreme BP strength preserves the original turn direction and at least a quarter of its curvature"),
			ActualTurn * OriginalTurn > 0.0 && FMath::Abs(ActualTurn) >= FMath::Abs(OriginalTurn) * 0.25 - 0.0001
			&& FMath::Abs(ActualTurn) <= FMath::Abs(OriginalTurn) * 2.0 + 0.0001);
	}
	TestTrue(TEXT("BP maximum angle bounds accumulated correction"), Drone->StrafeTrackingYaw > 0.0 && Drone->StrafeTrackingYaw <= Drone->StrafeTrackingMaxAngle + 0.001);
	const double StrongAngle = Drone->StrafeTrackingYaw;
	Drone->StrafeTrackingMaxAngle = 2.0f;
	SetArrivalTime(0.1);
	for (int32 Frame = 0; Frame < 120; ++Frame) Drone->UpdateStrafeTracking(Delta);
	TestTrue(TEXT("Reducing BP correction amount reduces the actual turn angle"), Drone->StrafeTrackingYaw > 0.0 && Drone->StrafeTrackingYaw <= 2.001 && Drone->StrafeTrackingYaw < StrongAngle);
	Drone->PathTravel = Drone->PathTargetDistance - Drone->AimLead;
	const double BeforePassing = Drone->StrafeTrackingYaw;
	Target->SetActorLocation(LockedPoint - Side * 5000.0);
	Drone->UpdateStrafeTracking(1.0f);
	TestTrue(TEXT("Tracking stops when bullets pass the attack point, before the drone reaches it"), Drone->bStrafeTrackingFinished && Drone->StrafeTrackingYaw == BeforePassing && Drone->PathTravel < Drone->PathTargetDistance);
	Drone->PathTravel -= 100.0;
	Drone->UpdateStrafeTracking(1.0f);
	TestEqual(TEXT("Finished attack does not reacquire a moving target"), Drone->StrafeTrackingYaw, BeforePassing);
	Drone->SetState(ETerStrafeDroneState::Holding);
	Drone->BeginStrafe(Target, &LockedPoint);
	Drone->BuildStrafePath();
	TestEqual(TEXT("Reused drones start with no old turn angle"), Drone->StrafeTrackingYaw, 0.0);
	TestTrue(TEXT("Reused drones clear integrated movement"), Drone->StrafeTrackingDisplacement.IsZero());
	TestFalse(TEXT("Reused drones reopen their tracking window"), Drone->bStrafeTrackingFinished);
	return true;
}

#endif
