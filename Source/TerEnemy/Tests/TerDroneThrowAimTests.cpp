#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerStrafeDrone.h"
#include "Character/TerDroneCarrierSphere.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/Abilities/TerGameplayAbility_RideDrone.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneThrowAimTest, "Ter.Drone.ThrowAim",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneThrowAimTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	ATerStrafeDrone* Drone = World->SpawnActor<ATerStrafeDrone>();
	Drone->CachedDroneMesh = NewObject<USkeletalMeshComponent>(Drone);
	Drone->CachedDroneMesh->SetupAttachment(Drone->GetRootComponent());
	Drone->CachedDroneMesh->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Mesh/SK_Drone02")));
	Drone->CachedDroneMesh->RegisterComponent();
	Drone->CachedMinigunMesh = NewObject<USkeletalMeshComponent>(Drone);
	Drone->CachedMinigunMesh->SetupAttachment(Drone->GetRootComponent());
	Drone->CachedMinigunMesh->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Ter/Enemy/Drone/Mesh/SK_Drone02_Minigun")));
	Drone->CachedMinigunMesh->RegisterComponent();
	if (!TestTrue(TEXT("Real minigun muzzle is available"), Drone->CachedMinigunMesh->DoesSocketExist(TEXT("Muzzle")))) return false;
	const FVector Origin = Drone->CachedDroneMesh->GetSocketTransform(TEXT("body")).TransformPosition(Drone->AimLensOffset);
	const FVector LaserDirection = Drone->CachedMinigunMesh->GetSocketTransform(TEXT("Muzzle")).GetUnitAxis(EAxis::X);
	ATerDroneCarrierSphere* Sphere = World->SpawnActor<ATerDroneCarrierSphere>();
	Sphere->SetActorLocation(Origin + LaserDirection * 1000.0);
	UAIHurtboxComponent* Hurtbox = Sphere->FindComponentByClass<UAIHurtboxComponent>();
	if (!TestNotNull(TEXT("Carrier hurtbox is available"), Hurtbox)) return false;
	Hurtbox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TestTrue(TEXT("Carrier deliberately ignores camera visibility traces"), Hurtbox->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Ignore);
	Drone->bRideActive = true;
	Drone->SetState(ETerStrafeDroneState::Ridden);
	Drone->UpdateRideLaser();
	FVector Point;
	if (!TestTrue(TEXT("Displayed laser exposes its actual endpoint"), Drone->TryGetRideAimPoint(Point))) return false;
	TestTrue(TEXT("Laser stops on the carrier rather than passing behind it"), Drone->bRideLaserHit && FVector::Dist(Origin, Point) < 1000.0);
	UTerGameplayAbility_RideDrone* Ride = NewObject<UTerGameplayAbility_RideDrone>();
	Ride->RideTarget = Drone;
	Ride->RideWorld = World;
	APlayerController* Controller = World->SpawnActor<APlayerController>();
	Ride->RideController = Controller;
	Ride->ThrowAimPoint = Ride->ComputeAimPoint();
	TestTrue(TEXT("Click captures the rendered laser point despite Visibility ignoring the carrier"), Ride->ThrowAimPoint.Equals(Point, 0.01));
	Drone->BeginThrowWindup();
	Controller->SetControlRotation(FRotator(65.0, -130.0, 0.0));
	Drone->SetActorLocationAndRotation(Point - FVector(120.0, -30.0, 15.0), FRotator(25.0, 110.0, 15.0));
	Drone->UpdateRideLaser();
	TestTrue(TEXT("Kick keeps the visible laser on the clicked world point while the drone moves and rotates"), Drone->AimDot->GetComponentLocation().Equals(Point, 0.01));
	TestTrue(TEXT("Kick does not retrace to a new target"), Ride->ComputeAimPoint().Equals(Point, 0.01));
	const FVector ExpectedDirection = (Point - Drone->GetActorLocation()).GetSafeNormal();
	TestTrue(TEXT("Near targets use the current launch position instead of the kick camera"),
		Ride->DirectionToAimPoint(Ride->ThrowAimPoint).Equals(ExpectedDirection, 0.0001));
	TestTrue(TEXT("Throw accepts the locked aim"), Drone->ThrowFromRide(Ride->DirectionToAimPoint(Ride->ThrowAimPoint)));
	TestTrue(TEXT("Actual projectile receives the same direction"), Drone->ThrowDirection.Equals(ExpectedDirection, 0.0001));
	return true;
}

#endif
