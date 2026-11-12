#if WITH_DEV_AUTOMATION_TESTS

#include "Character/TerDroneCarrierSphere.h"
#include "Character/TerStrafeDrone.h"
#include "Common/TerDroneCarrierDeathComponent.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Data/TerEnemyAttributeSet.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "UObject/Script.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneRideFinisherTest, "Ter.Drone.RideFinisher",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneRideFinisherTest::RunTest(const FString& Parameters)
{
	FEditorScriptExecutionGuard ScriptGuard;
	UClass* BP = LoadClass<ATerDroneCarrierSphere>(nullptr, TEXT("/Game/Ter/Enemy/DroneCarrier/Blueprint/BP_DroneCarrierSphere.BP_DroneCarrierSphere_C"));
	if (!TestNotNull(TEXT("Sphere blueprint"), BP)) return false;
	UTerDroneCarrierDeathComponent* Template = BP->GetDefaultObject<AActor>()->FindComponentByClass<UTerDroneCarrierDeathComponent>();
	if (!TestNotNull(TEXT("Authored shell configuration"), Template)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		Package->SetDirtyFlag(false);
	};
	ATerDroneCarrierSphere* Sphere = World->SpawnActor<ATerDroneCarrierSphere>();
	UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>(Sphere, TEXT("Body"));
	Body->SetupAttachment(Sphere->HoverPivot);
	Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Body->SetRelativeScale3D(FVector(5.12));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->RegisterComponent();
	Sphere->DeathComponent = NewObject<UTerDroneCarrierDeathComponent>(Sphere, NAME_None, RF_Transient, Template);
	Sphere->DeathComponent->RegisterComponent();
	UTerDroneCarrierDeathComponent* Armor = Sphere->DeathComponent;
	if (!TestTrue(TEXT("Prepare real armor geometry"), Armor->PrepareArmorPieces())) return false;
	Sphere->InitialHealth = 10000;
	Sphere->GetAbilitySystemComponent()->AddAttributeSetSubobject(Sphere->AttributeSet.Get());
	Sphere->InitAbilitySystemComponent();
	Sphere->CombatComponent->SetFinishReactionWithoutMontage(true);
	Sphere->CombatComponent->OnReactionRequested.AddUniqueDynamic(Sphere, &ATerDroneCarrierSphere::HandleCombatReaction);
	UAbilitySystemComponent* ASC = Sphere->GetAbilitySystemComponent();
	const auto Health = [ASC]() { return ASC->GetNumericAttribute(UTerEnemyAttributeSet::GetHealthAttribute()); };

	// 외부 장갑 한 장을 미니건으로 벗겨 노출부를 만든다.
	const FVector Hole = Armor->Panels[0]->Bounds.Origin;
	const FVector HoleDirection = (Armor->GetCenter() - Hole).GetSafeNormal();
	for (int32 Shot = 0; Shot < 5; ++Shot)
	{
		FTerCombatHitDispatchParams Hit;
		Hit.SourceAbilitySystem = ASC;
		Hit.Target = Sphere;
		Hit.HitId = TEXT("DroneRideMinigun");
		Hit.FixedDamage = 18;
		Hit.HitResult.HitObjectHandle = FActorInstanceHandle(Sphere);
		Hit.HitResult.ImpactPoint = Hole;
		Hit.AttackDirection = HoleDirection;
		FTerCombatHitDispatcher::Dispatch(Hit);
	}
	if (!TestEqual(TEXT("Five bullets strip one outer armor piece"), Armor->HoleLocal.Num(), 1)) return false;

	ATerStrafeDrone* Drone = World->SpawnActor<ATerStrafeDrone>();
	Drone->GetAbilitySystemComponent()->InitAbilityActorInfo(Drone, Drone);
	Drone->bRideActive = true;
	Drone->SetState(ETerStrafeDroneState::Ridden);
	auto AimFrom = [Drone](const FVector& At, const FVector& Direction, const bool bLaserHit)
	{
		Drone->SetActorLocation(At - Direction * 500.0f);
		Drone->bRideLaserValid = true;
		Drone->bRideLaserHit = bLaserHit;
		Drone->RideLaserPoint = At;
		return Drone->LockRideFinisher(At);
	};
	const FVector Intact = Armor->Panels[6]->Bounds.Origin;
	TestFalse(TEXT("Kicking at intact armor is an ordinary kick without the finisher camera"),
		AimFrom(Intact, (Armor->GetCenter() - Intact).GetSafeNormal(), true));
	TestFalse(TEXT("A laser that touches nothing never confirms a finisher"), AimFrom(Hole, HoleDirection, false));
	TestTrue(TEXT("Kicking while the laser rests on stripped armor confirms the finisher"), AimFrom(Hole, HoleDirection, true));
	TestTrue(TEXT("The confirmed target is the exposed carrier"), Drone->FinisherCarrier.Get() == Sphere);
	Drone->bFiring = true;
	Drone->BeginThrowWindup();
	TestFalse(TEXT("The minigun stops the moment the kick starts"), Drone->bFiring);
	const int32 HolesAtKick = Armor->HoleLocal.Num();
	Drone->StateTime = Drone->SpinUpTime + 1.0f;
	Drone->NextFireTime = 0.0f;
	Drone->TickRidden(1.0f / 60.0f);
	TestFalse(TEXT("The minigun stays silent while the kick plays"), Drone->bFiring);
	TestEqual(TEXT("No armor is stripped between the kick and the launch"), Armor->HoleLocal.Num(), HolesAtKick);

	// 차고 난 뒤 모체가 움직이고 드론은 엉뚱한 방향으로 출발해도, 확정된 노출부를 따라가 모체를 터뜨린다.
	Drone->bRideActive = false;
	Sphere->SetActorLocation(Sphere->GetActorLocation() + FVector(0.0, 180.0, 90.0));
	Drone->ThrowDirection = (HoleDirection + FVector(0.0, 0.0, 0.6)).GetSafeNormal();
	Drone->SetState(ETerStrafeDroneState::Thrown);
	for (int32 Frame = 0; Frame < 120 && Drone->State == ETerStrafeDroneState::Thrown; ++Frame) Drone->TickThrown(1.0f / 60.0f);
	TestTrue(TEXT("The confirmed finisher always ends in an explosion"), Drone->State == ETerStrafeDroneState::Wrecked);
	TestTrue(TEXT("The finisher destroys the carrier"), Health() <= 0.0f && Armor->IsDying());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneRideFallSteerTest, "Ter.Drone.RideFallSteer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneRideFallSteerTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	ATerStrafeDrone* Drone = World->SpawnActor<ATerStrafeDrone>();
	Drone->bRideActive = true;
	Drone->SetState(ETerStrafeDroneState::Ridden);
	auto Fall = [Drone](const FVector& Steer, const float Seconds)
	{
		Drone->RideHeading = FVector::ForwardVector;
		Drone->RideHorizontalSpeed = 300.0;
		Drone->SetRideFallSteer(Steer);
		for (float Time = 0.0f; Time < Seconds; Time += 1.0f / 60.0f) Drone->TickRidden(1.0f / 60.0f);
		return Drone->RideHeading;
	};
	const FVector Drift = Fall(FVector::ZeroVector, 1.0f);
	TestTrue(TEXT("Without input the drone keeps its slow sideways drift"),
		FMath::IsNearlyEqual(FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Drift, FVector::ForwardVector))), Drone->RideDriftTurnRate, 2.0f));
	const FVector Steered = Fall(FVector::RightVector, 90.0f / Drone->RideFallSteerTurnRate + 0.5f);
	TestTrue(TEXT("Holding a direction turns the fall toward it"), FVector::DotProduct(Steered, FVector::RightVector) > 0.999);
	const FVector Held = Fall(FVector::ForwardVector, 0.5f);
	TestTrue(TEXT("Holding the current heading keeps falling straight"), FVector::DotProduct(Held, FVector::ForwardVector) > 0.9999);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneRideAltitudeTest, "Ter.Drone.RideAltitude",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneRideAltitudeTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* Package = World->GetPackage();
		World->DestroyWorld(false);
		Package->SetDirtyFlag(false);
	};
	AActor* Terrain = World->SpawnActor<AActor>();
	UBoxComponent* Ground = NewObject<UBoxComponent>(Terrain);
	Terrain->SetRootComponent(Ground);
	Ground->SetBoxExtent(FVector(20000.0, 20000.0, 10.0));
	Ground->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Ground->SetCollisionObjectType(ECC_WorldStatic);
	Ground->SetCollisionResponseToAllChannels(ECR_Block);
	Ground->RegisterComponent();
	Ground->SetWorldLocation(FVector(0.0, 0.0, -10.0));

	// 검이 꽂힐 때 낮게 있어도, 먼저 같은 조종 고도까지 오른 뒤 하강을 시작한다.
	ATerStrafeDrone* Drone = World->SpawnActor<ATerStrafeDrone>();
	Drone->bRideActive = true;
	Drone->RideStartZ = 300.0;
	Drone->SetActorLocation(FVector(0.0, 0.0, 300.0));
	Drone->Velocity = FVector::ZeroVector;
	Drone->EnterRidden();
	const double Ceiling = Drone->GetRideCeilingZ();
	double Lowest = Drone->GetActorLocation().Z;
	for (int32 Frame = 0; Frame < 300 && !Drone->bRideSettled; ++Frame)
	{
		Drone->TickRidden(1.0f / 60.0f);
		Lowest = FMath::Min(Lowest, Drone->GetActorLocation().Z);
	}
	TestTrue(TEXT("A low mount climbs to the common steering altitude first"), Drone->bRideSettled && Drone->GetActorLocation().Z > Ceiling - 15.0);
	TestTrue(TEXT("It never sinks toward the ground while settling"), Lowest > 250.0);
	for (int32 Frame = 0; Frame < 60; ++Frame) Drone->TickRidden(1.0f / 60.0f);
	TestTrue(TEXT("After settling the powerless drone starts to descend"), Drone->Velocity.Z < 0.0);

	// 던지면 바로 바닥에 걸릴 높이까지 내려오면 그 자리에서 터지고 탑승이 끝난다.
	bool bEnded = false;
	ETerRideEndReason EndReason = ETerRideEndReason::Interrupted;
	Drone->GetOnRideEnded().AddLambda([&bEnded, &EndReason](const ETerRideEndReason Reason) { bEnded = true; EndReason = Reason; });
	Drone->SetActorLocation(FVector(0.0, 0.0, Drone->ThrowHitRadius + 5.0));
	Drone->TickRidden(1.0f / 60.0f);
	TestTrue(TEXT("Reaching kick-ground height ends the ride as grounded"), bEnded && EndReason == ETerRideEndReason::Grounded && !Drone->bRideActive);
	TestTrue(TEXT("The drone explodes there at once instead of rolling on"), Drone->bCrashGrounded);
	return true;
}

#endif
