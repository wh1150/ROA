#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/Projectile/TerBossMissileActor.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Curves/CurveVector.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossMissileActorTest, "Ter.Boss.MissileActor.Flight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossMissileActorTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	const auto SpawnBox = [World](FVector Location, FVector Extent)
	{
		AActor* Actor = World->SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->SetBoxExtent(Extent);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Box->SetCollisionObjectType(ECC_WorldStatic);
		Box->SetCollisionResponseToAllChannels(ECR_Block);
		Box->RegisterComponent();
		Actor->SetActorLocation(Location);
		return Actor;
	};
	SpawnBox(FVector(0, 0, -10), FVector(2000, 2000, 10));
	// 실제 구성은 BP 소유다. 순수 C++ 비행 테스트에서는 같은 태그 메시를 구성한다.
	const auto AddIndicator = [](ABossMissileActor* Actor)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Actor);
		Mesh->SetupAttachment(Actor->GetRootComponent());
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
		Mesh->ComponentTags.Add(TEXT("Missile.ImpactIndicator"));
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->RegisterComponent();
	};
	ABossMissileActor* Missile = World->SpawnActor<ABossMissileActor>(FVector(-500, 0, 100), FRotator::ZeroRotator);
	AddIndicator(Missile);
	Missile->ImpactIndicatorMaterial = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/Ter/Boss/Crunch/Projectile/"
			"MI_Crunch_MissileImpact_Surface.MI_Crunch_MissileImpact_Surface"));
	TestNotNull(TEXT("The surface material exists"), Missile->ImpactIndicatorMaterial.Get());
	Missile->ExplosionRadius = 350.0f;
	TestTrue(TEXT("A missile accepts its fixed target"), Missile->Launch(FVector(500, 0, 0)));
	UStaticMeshComponent* Indicator = Missile->ImpactIndicator;
	if (!TestNotNull(TEXT("Launch creates the landing indicator"), Indicator)) { return false; }
	const FVector IndicatorTarget(500, 0, Missile->ImpactIndicatorHeight);
	TestTrue(TEXT("Indicator is centred on the target"),
		Indicator->GetComponentLocation().Equals(IndicatorTarget));
	TestTrue(TEXT("Indicator size uses the explosion radius"),
		FMath::IsNearlyEqual(Indicator->GetComponentScale().X, 7.0, 0.01));
	TestFalse(TEXT("A flying missile cannot be retargeted"), Missile->Launch(FVector(1000, 0, 0)));
	Missile->Tick(0.3f);
	const float EarlyDistance = Missile->GetActorLocation().X + 500.0f;
	TestTrue(TEXT("The cylinder rises into the arc"), Missile->GetActorLocation().Z > 200.0f);
	TestTrue(TEXT("Early motion is slow"), EarlyDistance < 100.0f);
	TestTrue(TEXT("Indicator stays at the target while the missile moves"),
		Indicator->GetComponentLocation().Equals(IndicatorTarget));
	Missile->Tick(0.3f);
	TestTrue(TEXT("The middle of the trajectory stays above the ground"), Missile->GetActorLocation().Z > 400.0f);
	Missile->Tick(0.3f);
	const float BeforeDescentX = Missile->GetActorLocation().X;
	Missile->Tick(0.3f);
	TestTrue(TEXT("Ground contact impacts once"), Missile->bHasImpacted);
	TestTrue(TEXT("The late descent is faster than the early rise"), Missile->GetActorLocation().X - BeforeDescentX > EarlyDistance * 3.0f);
	TestFalse(TEXT("Impact stops flight"), Missile->bIsFlying);
	TestTrue(TEXT("Impact removes the missile actor"), Missile->IsActorBeingDestroyed());
	TestTrue(TEXT("Impact removes its indicator"), Missile->ImpactIndicator == nullptr && !Indicator->IsRegistered());
	TestTrue(TEXT("Sweep stops above the floor instead of tunnelling through it"), Missile->GetActorLocation().Z >= 7.0f);

	AActor* Wall = SpawnBox(FVector(0, 500, 300), FVector(10, 100, 1000));
	ABossMissileActor* Blocked = World->SpawnActor<ABossMissileActor>(FVector(-500, 500, 100), FRotator::ZeroRotator);
	Blocked->Launch(FVector(500, 500, 0));
	for (int32 Index = 0; Index < 24 && !Blocked->bHasImpacted; ++Index) { Blocked->Tick(0.05f); }
	TestTrue(TEXT("A wall can impact the missile before its target"), Blocked->bHasImpacted);
	TestTrue(TEXT("Collision is detected on the launch side of the wall"), Blocked->GetActorLocation().X < 0.0f);

	ABossMissileActor* Owned = World->SpawnActor<ABossMissileActor>(FVector(-500, 500, 100), FRotator::ZeroRotator);
	Owned->SetOwner(Wall);
	Owned->Launch(FVector(500, 500, 0));
	for (int32 Index = 0; Index < 24 && !Owned->bHasImpacted; ++Index) { Owned->Tick(0.05f); }
	TestTrue(TEXT("The source actor is ignored by the moving collision"), Owned->GetActorLocation().X > 400.0f);
	ABossMissileActor* Removed = World->SpawnActor<ABossMissileActor>(FVector(-500, 0, 100), FRotator::ZeroRotator);
	AddIndicator(Removed);
	Removed->ImpactIndicatorMaterial = Missile->ImpactIndicatorMaterial;
	Removed->Launch(FVector(500, 0, 0));
	UStaticMeshComponent* RemovedIndicator = Removed->ImpactIndicator;
	Removed->Destroy();
	TestTrue(TEXT("Removing a missile early leaves no indicator"), Removed->ImpactIndicator == nullptr
		&& RemovedIndicator && !RemovedIndicator->IsRegistered());
	ABossMissileActor* Curved = World->SpawnActor<ABossMissileActor>(FVector(-500, -500, 100), FRotator::ZeroRotator);
	Curved->FlightPathCurve = LoadObject<UCurveVector>(nullptr,
		TEXT("/Game/Ter/Boss/Crunch/Projectile/CV_Crunch_MissileFlight.CV_Crunch_MissileFlight"));
	TestNotNull(TEXT("The authored flight curve exists"), Curved->FlightPathCurve.Get());
	Curved->Launch(FVector(500, -500, 0));
	Curved->Tick(0.12f);
	TestTrue(TEXT("The custom path rises while advancing from launch"),
		Curved->GetActorLocation().Z > 200 && Curved->GetActorLocation().X > -420);
	Curved->Tick(0.18f);
	TestTrue(TEXT("The custom path continues a rounded ascent"),
		Curved->GetActorLocation().Z > 450 && Curved->GetActorLocation().X > -300);
	Curved->Tick(0.6f);
	TestTrue(TEXT("The custom path turns toward its target while descending"),
		Curved->GetActorLocation().Z < 650 && Curved->GetActorLocation().X > -100);
	Curved->Tick(0.3f);
	TestTrue(TEXT("The custom path still impacts its fixed ground target"), Curved->bHasImpacted
		&& FMath::Abs(Curved->GetActorLocation().X - 500) < 25 && Curved->GetActorLocation().Z >= 7);
	float MinHeight = TNumericLimits<float>::Max();
	float MaxHeight = 0.0f;
	bool bLeft = false;
	bool bRight = false;
	for (int32 Index = 0; Index < 32; ++Index)
	{
		ABossMissileActor* Varied = World->SpawnActor<ABossMissileActor>(FVector(-500, -800, 100), FRotator::ZeroRotator);
		Varied->FlightPathCurve = Curved->FlightPathCurve;
		Varied->ArcHeightScaleRange = FVector2D(0.65, 1.35);
		Varied->LateralArcSpread = 240.0f;
		Varied->Launch(FVector(500, -800, 100));
		Varied->Tick(Varied->FlightDuration * 0.4f);
		const FVector Sample = Varied->GetActorLocation();
		MinHeight = FMath::Min(MinHeight, static_cast<float>(Sample.Z));
		MaxHeight = FMath::Max(MaxHeight, static_cast<float>(Sample.Z));
		bLeft |= Sample.Y < -800;
		bRight |= Sample.Y > -800;
		Varied->Tick(Varied->FlightDuration * 0.6f);
		TestTrue(TEXT("Varied paths preserve their target"), Varied->GetActorLocation().Equals(FVector(500, -800, 100), 0.1));
	}
	TestTrue(TEXT("Missiles use different arc heights"), MaxHeight - MinHeight > 100.0f);
	TestTrue(TEXT("Missiles arc to both sides"), bLeft && bRight);
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
