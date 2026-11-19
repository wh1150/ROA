#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerStrafeDrone.h"
#include "Common/TerDroneSquadComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneCarrierAvoidanceTest, "Ter.Drone.CarrierAvoidance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneCarrierAvoidanceTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	AActor* Carrier = World->SpawnActor<AActor>();
	UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>(Carrier, TEXT("Body"));
	Carrier->SetRootComponent(Body);
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere")));
	Body->SetWorldScale3D(FVector(4.0));
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->RegisterComponent();
	ATargetPoint* Target = World->SpawnActor<ATargetPoint>();
	Target->SetActorLocation(FVector(1000.0, 0.0, 0.0));
	UTerDroneSquadComponent* Squad = NewObject<UTerDroneSquadComponent>(Carrier);
	Squad->RegisterComponent();
	Squad->DroneClass = ATerStrafeDrone::StaticClass();
	Squad->StartSquad(Target);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		ATerStrafeDrone* Drone = Squad->AcquireDrone();
		Drone->CachedDroneMesh = NewObject<USkeletalMeshComponent>(Drone);
		Drone->CachedDroneMesh->SetupAttachment(Drone->GetRootComponent());
		Drone->CachedDroneMesh->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Mesh/SK_Drone02")));
		Drone->CachedDroneMesh->RegisterComponent();
		Drone->CachedMinigunMesh = NewObject<USkeletalMeshComponent>(Drone);
		Drone->CachedMinigunMesh->SetupAttachment(Drone->GetRootComponent());
		Drone->CachedMinigunMesh->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Mesh/SK_Drone02_Minigun")));
		Drone->CachedMinigunMesh->RegisterComponent();
		Drone->InitializeAimScan();
		Drone->SetState(ETerStrafeDroneState::Holding);
		Squad->DroneSlots[Index] = Index;
	}
	ATerStrafeDrone* Blocked = Squad->Drones[0];
	ATerStrafeDrone* Clear = Squad->Drones[1];
	Blocked->SetActorLocation(FVector(-1000.0, 0.0, 0.0));
	Clear->SetActorLocation(FVector(1000.0, 1000.0, 0.0));
	for (int32 Sample = 0; Sample < 30; ++Sample)
		TestEqual(TEXT("Occluded drones are excluded from strafe selection even without Visibility collision"), Squad->FindStrafeCandidate(INDEX_NONE), 1);
	TestEqual(TEXT("A blocked side has no fallback attacker"), Squad->FindStrafeCandidate(0), INDEX_NONE);
	TestFalse(TEXT("Delayed strafers recheck the current carrier obstruction"), Squad->StartStrafe(0, Target));
	Squad->UpdateAimedAttack();
	TestTrue(TEXT("Aimed selection also uses only unobstructed drones"), Squad->AimedAttacker.Get() == Clear);
	Clear->SetState(ETerStrafeDroneState::Holding);
	// 총구 오프셋을 포함해 사선이 정확히 본체 중심을 지나도록 배치한다.
	Clear->AddActorWorldOffset(FVector(-1000.0, 0.0, 0.0) - Clear->GetAttackOrigin());
	TestFalse(TEXT("All-blocked fixture places the second muzzle behind the sphere"), Squad->HasClearCarrierLine(Clear, Target->GetActorLocation()));
	Squad->AimedAttacker.Reset();
	Squad->UpdateAimedAttack();
	TestFalse(TEXT("No aimed attack starts when every drone is behind the carrier"), Squad->AimedAttacker.IsValid());
	Blocked->SetActorLocation(FVector(-1000.0, 0.0, 1000.0));
	TestTrue(TEXT("A clear line above the sphere is not blocked by a 2D cylinder"), Squad->HasClearCarrierLine(Blocked, Target->GetActorLocation()));

	Blocked->FloatAmplitude = FVector::ZeroVector;
	Blocked->SetAvoidSphere(FVector::ZeroVector, 350.0f, FVector::ForwardVector);
	Blocked->SetHoldPoint(FVector(1000.0, 0.0, 0.0));
	Blocked->SetActorLocation(FVector(-1000.0, 0.0, 0.0));
	Blocked->Velocity = FVector(1200.0, 0.0, 0.0);
	Blocked->SmoothedHoldVelocity = FVector::ZeroVector;
	for (int32 Step = 0; Step < 600; ++Step)
	{
		const FVector Before = Blocked->GetActorLocation();
		Blocked->TickHold(1.0f / 60.0f);
		TestTrue(TEXT("Every movement segment stays outside the carrier clearance despite initial inward inertia"),
			FMath::PointDistToSegmentSquared(FVector::ZeroVector, Before, Blocked->GetActorLocation()) >= FMath::Square(349.9));
	}
	TestTrue(TEXT("Drone temporarily leaves formation, passes around the carrier and rejoins its goal"), FVector::Dist(Blocked->GetActorLocation(), FVector(1000.0, 0.0, 0.0)) < 100.0);
	TestTrue(TEXT("A long frame cannot tunnel through the sphere"), Blocked->ConstrainFormationStep(FVector(-1000.0, 0.0, 0.0), FVector(1000.0, 0.0, 0.0)).X <= -350.0);
	Blocked->SetActorLocation(FVector(-400.0, 0.0, 0.0));
	Blocked->SetState(ETerStrafeDroneState::Recovering);
	Blocked->Velocity = FVector(1200.0, 0.0, 0.0);
	for (int32 Step = 0; Step < 600; ++Step)
	{
		const FVector Before = Blocked->GetActorLocation();
		if (Blocked->GetState() == ETerStrafeDroneState::Recovering) Blocked->TickRecover(1.0f / 60.0f);
		else Blocked->TickHold(1.0f / 60.0f);
		TestTrue(TEXT("Returning attack drones also cannot carry their momentum through the carrier"),
			FMath::PointDistToSegmentSquared(FVector::ZeroVector, Before, Blocked->GetActorLocation()) >= FMath::Square(349.9));
	}
	TestTrue(TEXT("Recovery detour eventually rejoins formation"), FVector::Dist(Blocked->GetActorLocation(), FVector(1000.0, 0.0, 0.0)) < 100.0);
	Blocked->SetActorLocation(FVector(0.0, 0.0, 1000.0));
	Blocked->SetHoldPoint(FVector(0.0, 0.0, -1000.0));
	Blocked->Velocity = FVector(0.0, 0.0, -1200.0);
	for (int32 Step = 0; Step < 600; ++Step)
	{
		const FVector Before = Blocked->GetActorLocation();
		Blocked->TickHold(1.0f / 60.0f);
		TestTrue(TEXT("Descending formation movement also avoids the sphere in 3D"),
			FMath::PointDistToSegmentSquared(FVector::ZeroVector, Before, Blocked->GetActorLocation()) >= FMath::Square(349.9));
	}
	TestTrue(TEXT("Vertical detour reaches the opposite side"), FVector::Dist(Blocked->GetActorLocation(), FVector(0.0, 0.0, -1000.0)) < 100.0);
	return true;
}

#endif
