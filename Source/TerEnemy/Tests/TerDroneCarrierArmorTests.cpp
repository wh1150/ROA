#if WITH_DEV_AUTOMATION_TESTS

#include "Common/TerDroneCarrierDeathComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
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
	const int32 PreparedCount = Armor->Chunks.Num() + Armor->Panels.Num();
	TestTrue(TEXT("Death reuses the damaged shell"), Armor->BeginDeath(Direction));
	TestEqual(TEXT("Death does not duplicate pieces"), Armor->Chunks.Num() + Armor->Panels.Num(), PreparedCount);
	TestFalse(TEXT("Death stops the live spark timer"), World->GetTimerManager().IsTimerActive(Armor->ArmorSparkTimer));
	return true;
}

#endif
