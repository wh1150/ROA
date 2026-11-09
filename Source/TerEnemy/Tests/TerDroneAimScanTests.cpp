#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerStrafeDrone.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneAimScanTest, "Ter.Drone.AimScan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneAimScanTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	ATerStrafeDrone* Drone = World->SpawnActor<ATerStrafeDrone>();
	Drone->InitializeAimScan();
	if (!TestNotNull(TEXT("Scan ray mesh is available before combat"), Drone->AimScan->GetStaticMesh().Get())) return false;
	TestEqual(TEXT("Fixed ray pool"), Drone->AimScan->GetInstanceCount(), 16);
	AActor* WallOwner = World->SpawnActor<AActor>();
	UStaticMeshComponent* Wall = NewObject<UStaticMeshComponent>(WallOwner);
	WallOwner->SetRootComponent(Wall);
	Wall->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Wall->SetWorldLocation(FVector(1000, 0, 0));
	Wall->SetWorldScale3D(FVector(.2, 100, 100));
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Wall->SetCollisionResponseToAllChannels(ECR_Block);
	Wall->RegisterComponent();
	Drone->SetState(ETerStrafeDroneState::AimCharging);
	Drone->UpdateAimScan(FVector::ZeroVector, FVector::ForwardVector, FMath::DegreesToRadians(14.0f));
	FTransform FirstTransform;
	Drone->AimScan->GetInstanceTransform(0, FirstTransform, true);
	const FVector FirstDirection = Drone->AimScanRays[0].Direction;
	int32 Active = 0;
	bool bDifferentDirections = false;
	for (int32 Index = 0; Index < Drone->AimScanRayCount; ++Index)
	{
		if (Drone->AimScan->PerInstanceSMCustomData[Index] <= 0) continue;
		++Active;
		const FVector Direction = Drone->AimScanRays[Index].Direction;
		TestTrue(TEXT("Random shot remains inside the charging cone"), Direction.X >= FMath::Cos(FMath::DegreesToRadians(14.0f)) - .00001);
		bDifferentDirections |= !Direction.Equals(FirstDirection, .001);
		FTransform Transform;
		Drone->AimScan->GetInstanceTransform(Index, Transform, true);
		const FVector End = Transform.TransformPosition(FVector(100, 0, 0));
		TestTrue(TEXT("Ray stops on the wall surface"), FMath::IsNearlyEqual(End.X, 990.0, .1));
	}
	TestEqual(TEXT("New ray work is bounded per update"), Active, 6);
	TestTrue(TEXT("Many independent directions, not one rotating ray"), bDifferentDirections);
	Drone->StateTime = .002f;
	Drone->UpdateAimScan(FVector::ZeroVector, FVector::ForwardVector, FMath::DegreesToRadians(14.0f));
	FTransform StillTransform;
	Drone->AimScan->GetInstanceTransform(0, StillTransform, true);
	TestTrue(TEXT("A live shot does not sweep or rotate"), FirstTransform.Equals(StillTransform));
	Drone->StateTime = .01f;
	Drone->UpdateAimScan(FVector::ZeroVector, FVector::ForwardVector, FMath::DegreesToRadians(2.0f));
	for (int32 Index = 0; Index < Drone->AimScanRayCount; ++Index)
	{
		if (Drone->AimScan->PerInstanceSMCustomData[Index] > 0)
			TestTrue(TEXT("Old rays outside the shrinking cone are removed"), Drone->AimScanRays[Index].Direction.X >= FMath::Cos(FMath::DegreesToRadians(2.0f)) - .00001);
	}
	Drone->StateTime = 1.0f;
	Drone->UpdateAimScan(FVector::ZeroVector, FVector::ForwardVector, FMath::DegreesToRadians(2.0f));
	Active = 0;
	for (const float Value : Drone->AimScan->PerInstanceSMCustomData) Active += Value > 0 ? 1 : 0;
	TestEqual(TEXT("A hitch does not produce an unbounded catch-up burst"), Active, 6);
	TestEqual(TEXT("No new instances allocated while firing"), Drone->AimScan->GetInstanceCount(), 16);
	Drone->SetState(ETerStrafeDroneState::AimBurst);
	TestFalse(TEXT("Focused attack stops the random scan"), Drone->AimScan->IsVisible());
	Drone->SetState(ETerStrafeDroneState::Holding);
	TestFalse(TEXT("Interrupted attack stops the scan"), Drone->AimScan->IsVisible());
	return true;
}

#endif
