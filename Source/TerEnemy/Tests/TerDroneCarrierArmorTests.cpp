#if WITH_DEV_AUTOMATION_TESTS

#include "Common/TerDroneCarrierDeathComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "TimerManager.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDroneCarrierArmorTest, "Ter.Drone.CarrierArmor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDroneCarrierArmorTest::RunTest(const FString& Parameters)
{
	UClass* CarrierClass = LoadClass<AActor>(nullptr, TEXT("/Game/Ter/Enemy/DroneCarrier/Blueprint/BP_DroneCarrierSphere.BP_DroneCarrierSphere_C"));
	if (!TestNotNull(TEXT("Carrier blueprint"), CarrierClass)) return false;
	UTerDroneCarrierDeathComponent* Template = CarrierClass->GetDefaultObject<AActor>()->FindComponentByClass<UTerDroneCarrierDeathComponent>();
	if (!TestNotNull(TEXT("Configured death component"), Template)) return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		UPackage* TestPackage = World->GetPackage();
		World->DestroyWorld(false);
		TestPackage->SetDirtyFlag(false);
	};
	AActor* Owner = World->SpawnActor<AActor>();
	USceneComponent* Pivot = NewObject<USceneComponent>(Owner, TEXT("HoverPivot"));
	Owner->SetRootComponent(Pivot);
	Pivot->RegisterComponent();
	UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>(Owner, TEXT("Body"));
	Body->SetupAttachment(Pivot);
	Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Body->SetRelativeScale3D(FVector(5.12));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->RegisterComponent();
	UTerDroneCarrierDeathComponent* Armor = NewObject<UTerDroneCarrierDeathComponent>(Owner, NAME_None, RF_Transient, Template);
	Armor->RegisterComponent();
	if (!TestTrue(TEXT("Prebuild full shell"), Armor->PrepareArmorPieces())) return false;
	TestEqual(TEXT("Fine shell and panels cover the entire body"), Armor->Chunks.Num() + Armor->Panels.Num(), 74);
	TestEqual(TEXT("Every outer armor piece has an inner armor layer beneath it"), Armor->InnerChunks.Num(), 74);
	const FVector Point = Armor->Panels[0]->Bounds.Origin;
	const FVector Direction = (Armor->GetCenter() - Point).GetSafeNormal();
	FHitResult DroneHit;
	bool bCore = false;
	auto TraceDrone = [&](const FVector& At, const FVector& Dir)
	{
		return Armor->TraceThrownDroneImpact(At - Dir * 500.0f, At + Dir * 500.0f, DroneHit, bCore);
	};
	TestTrue(TEXT("Thrown drone hits intact shell"), TraceDrone(Point, Direction));
	TestFalse(TEXT("Intact shell shields the core"), bCore);
	for (int32 Hit = 0; Hit < 4; ++Hit) Armor->ReceiveRideMinigunHit(Point, Direction);
	TestEqual(TEXT("Four hits do not break armor"), Armor->HoleLocal.Num(), 0);
	TestFalse(TEXT("Original body stays visible until a piece breaks"), Armor->bArmorVisible);
	Armor->ReceiveRideMinigunHit(Point, Direction);
	TestEqual(TEXT("Fifth hit opens one hole"), Armor->HoleLocal.Num(), 1);
	TestTrue(TEXT("Thrown drone reaches a surface through the hole"), TraceDrone(Point, Direction));
	TestTrue(TEXT("Broken shell exposes the core to a direct drone impact"), bCore);
	TestTrue(TEXT("Switch to fractured body"), Armor->bArmorVisible);
	TestFalse(TEXT("Intact body no longer hides the hole"), Body->IsVisible());
	TestTrue(TEXT("Live sparks are scheduled"), World->GetTimerManager().IsTimerActive(Armor->ArmorSparkTimer));
	for (int32 Hit = 0; Hit < 6; ++Hit) Armor->ReceiveRideMinigunHit(Point, Direction);
	TestEqual(TEXT("Hits through a broken hole do not break rear armor"), Armor->HoleLocal.Num(), 1);
	const FVector OtherPoint = Armor->Panels[6]->Bounds.Origin;
	const FVector OtherDirection = (Armor->GetCenter() - OtherPoint).GetSafeNormal();
	TestTrue(TEXT("Another intact side still blocks a thrown drone"), TraceDrone(OtherPoint, OtherDirection));
	TestFalse(TEXT("One hole does not expose the whole sphere"), bCore);
	for (int32 Hit = 0; Hit < 4; ++Hit) Armor->ReceiveRideMinigunHit(OtherPoint, OtherDirection);
	TestEqual(TEXT("Another part counts independently"), Armor->HoleLocal.Num(), 1);
	Armor->ReceiveRideMinigunHit(OtherPoint, OtherDirection);
	TestEqual(TEXT("Five hits open the second hole"), Armor->HoleLocal.Num(), 2);
	const FVector TopPoint = Armor->Chunks.Last()->Bounds.Origin;
	const FVector TopDirection = (Armor->GetCenter() - TopPoint).GetSafeNormal();
	for (int32 Hit = 0; Hit < 5; ++Hit) Armor->ReceiveRideMinigunHit(TopPoint, TopDirection);
	TestEqual(TEXT("Fine shell at the top also breaks after five hits"), Armor->HoleLocal.Num(), 3);
	TestTrue(TEXT("Fine shell was actually ejected"), Armor->Chunks.Last()->IsSimulatingPhysics());
	TestFalse(TEXT("Stripping outer armor never releases the inner armor"),
		Armor->InnerChunks.ContainsByPredicate([&Armor](const UStaticMeshComponent* Piece) { return Armor->IsReleased(Piece); }));
	UStaticMeshComponent* Landed = Armor->Chunks.Last();
	FTerDroneDebrisFall* Fall = Armor->FallingDebris.FindByPredicate([Landed](const FTerDroneDebrisFall& Entry) { return Entry.Piece.Get() == Landed; });
	if (!TestNotNull(TEXT("Ejected shell is tracked until it lands"), Fall)) return false;
	Fall->LastVelocity = FVector(300.0, 0.0, -1200.0);
	FHitResult Wall;
	Wall.ImpactNormal = FVector::ForwardVector;
	Armor->HandleDebrisHit(Landed, nullptr, nullptr, FVector::ZeroVector, Wall);
	TestTrue(TEXT("Grazing a wall does not stop the debris"), Landed->IsSimulatingPhysics());
	const FVector Before = Landed->GetComponentLocation();
	AActor* Terrain = World->SpawnActor<AActor>();
	UStaticMeshComponent* TerrainMesh = NewObject<UStaticMeshComponent>(Terrain);
	Terrain->SetRootComponent(TerrainMesh);
	TerrainMesh->RegisterComponent();
	AActor* Robot = World->SpawnActor<APawn>();
	FHitResult Ground;
	Ground.ImpactNormal = FVector::UpVector;
	Ground.ImpactPoint = Landed->Bounds.Origin - FVector(0.0, 0.0, 20.0);
	Armor->DebrisEmbedTime = 0.0f;
	Armor->HandleDebrisHit(Landed, Robot, TerrainMesh, FVector::ZeroVector, Ground);
	TestTrue(TEXT("Landing on a robot or drone does not freeze the debris mid-air"), Landed->IsSimulatingPhysics());
	FHitResult Above = Ground;
	Above.ImpactPoint = Landed->Bounds.Origin + FVector(0.0, 0.0, 20.0);
	Armor->HandleDebrisHit(Landed, Terrain, TerrainMesh, FVector::ZeroVector, Above);
	TestTrue(TEXT("Touching something above the piece is not a landing"), Landed->IsSimulatingPhysics());
	Armor->HandleDebrisHit(Landed, Terrain, TerrainMesh, FVector::ZeroVector, Ground);
	Armor->UpdateFallingDebris();
	TestFalse(TEXT("Heavy debris stops on the ground instead of bouncing or rocking"), Landed->IsSimulatingPhysics());
	TestTrue(TEXT("Debris digs into the ground along its fall"), Landed->GetComponentLocation().Z < Before.Z - Armor->DebrisEmbedDepthMin + 0.1);
	TestTrue(TEXT("Embedded debris still counts as released armor"), Armor->IsReleased(Landed));
	const int32 PreparedCount = Armor->Chunks.Num() + Armor->Panels.Num();
	TestTrue(TEXT("Death reuses the damaged shell"), Armor->BeginDeath(Direction));
	TestEqual(TEXT("Death does not duplicate pieces"), Armor->Chunks.Num() + Armor->Panels.Num(), PreparedCount);
	TestFalse(TEXT("Death stops the live spark timer"), World->GetTimerManager().IsTimerActive(Armor->ArmorSparkTimer));
	UStaticMeshComponent* PowerCore = Armor->PowerCore;
	if (!TestTrue(TEXT("Interior chamber is built from deck shards and the power core"), Armor->DeckPieces.Num() >= 8 && PowerCore)) return false;
	const double CoreZ = PowerCore->Bounds.Origin.Z;
	TestTrue(TEXT("Shards form a floor below the power core and a ceiling above it"),
		Armor->DeckPieces.ContainsByPredicate([CoreZ](const UStaticMeshComponent* Piece) { return Piece->Bounds.Origin.Z < CoreZ; })
		&& Armor->DeckPieces.ContainsByPredicate([CoreZ](const UStaticMeshComponent* Piece) { return Piece->Bounds.Origin.Z > CoreZ; }));
	TestTrue(TEXT("Chamber is seen through the shell instead of the core sphere"),
		!Armor->DeckPieces.ContainsByPredicate([](const UStaticMeshComponent* Piece) { return !Piece->IsVisible(); })
		&& PowerCore->IsVisible() && !Armor->Core->IsVisible());
	Armor->Explode(Armor->GetCenter() - FVector(0.0, 0.0, Armor->BodyRadius));
	TestFalse(TEXT("Explosion does not relaunch debris already embedded in the ground"), Landed->IsSimulatingPhysics());
	TestTrue(TEXT("Floor and ceiling shatter and fly off with the shell"),
		!Armor->DeckPieces.ContainsByPredicate([](const UStaticMeshComponent* Piece) { return !Piece->IsSimulatingPhysics() || !Piece->IsVisible(); }));
	TestTrue(TEXT("Inner armor breaks apart only when the sphere explodes"),
		!Armor->InnerChunks.ContainsByPredicate([&Armor](const UStaticMeshComponent* Piece) { return !Armor->IsReleased(Piece); }));
	const FVector Spin = PowerCore->GetPhysicsAngularVelocityInDegrees();
	TestTrue(TEXT("Power core flies free and tips over sideways (roll)"),
		PowerCore->IsSimulatingPhysics() && PowerCore->IsVisible() && Spin.Size2D() > 20.0 && FMath::Abs(Spin.Z) < 1.0);

	// 동력 코어는 처음 바닥에 닿으면 한 번 튀어 오르고, 다음 접촉에서 박힌다.
	FTerDroneDebrisFall* CoreFall = Armor->FallingDebris.FindByPredicate([PowerCore](const FTerDroneDebrisFall& Entry) { return Entry.Piece.Get() == PowerCore; });
	if (!TestNotNull(TEXT("Power core is tracked until it lands"), CoreFall)) return true;
	CoreFall->LastVelocity = FVector(200.0, 0.0, -900.0);
	FHitResult CoreGround = Ground;
	CoreGround.ImpactPoint = PowerCore->Bounds.Origin - FVector(0.0, 0.0, 30.0);
	Armor->HandleDebrisHit(PowerCore, Terrain, TerrainMesh, FVector::ZeroVector, CoreGround);
	TestTrue(TEXT("The first landing bounces the core back up"), PowerCore->IsSimulatingPhysics() && PowerCore->GetPhysicsLinearVelocity().Z > 100.0);
	Armor->HandleDebrisHit(PowerCore, Terrain, TerrainMesh, FVector::ZeroVector, CoreGround);
	TestTrue(TEXT("The same contact right after the bounce is not a second landing"), PowerCore->IsSimulatingPhysics());
	CoreFall = Armor->FallingDebris.FindByPredicate([PowerCore](const FTerDroneDebrisFall& Entry) { return Entry.Piece.Get() == PowerCore; });
	if (CoreFall) CoreFall->IgnoreHitsUntil = 0.0f;
	Armor->HandleDebrisHit(PowerCore, Terrain, TerrainMesh, FVector::ZeroVector, CoreGround);
	TestFalse(TEXT("After one bounce the heavy core embeds like the rest of the wreck"), PowerCore->IsSimulatingPhysics());
	return true;
}

#endif
