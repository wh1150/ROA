#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Suget/TerCompanionPeekCoverComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

struct FTerCompanionCoverTestAccess
{
	static bool Drain(UTerCompanionPeekCoverComponent& Finder, int32 Queries, int32 Operations, int32& Slices)
	{
		Slices = 0;
		while (Finder.SearchStatus == ETerCompanionCoverSearchStatus::Pending && Slices < 16384)
		{
			UTerCompanionPeekCoverComponent::FSearchBudget Budget;
			Budget.Queries = Queries;
			Budget.Operations = Operations;
			Budget.Deadline = TNumericLimits<double>::Max();
			Finder.AdvanceSearch(Budget);
			if (Budget.Queries < 0 || Budget.Operations < 0) return false;
			++Slices;
		}
		return Finder.SearchStatus != ETerCompanionCoverSearchStatus::Pending;
	}
	static bool ExpiredBudgetYields(UTerCompanionPeekCoverComponent& Finder)
	{
		const auto Before = Finder.Search.Phase;
		UTerCompanionPeekCoverComponent::FSearchBudget Budget;
		Finder.AdvanceSearch(Budget);
		return Finder.Search.Phase == Before && Budget.Queries == 64 && Budget.Operations == 2048;
	}
	static bool DebugPreparationSkipped(const UTerCompanionPeekCoverComponent& Finder)
	{
		return Finder.DebugRows.IsEmpty() && Finder.DebugCandidateNumber == 0;
	}
	static bool HasUnvalidatedCandidates(const UTerCompanionPeekCoverComponent& Finder)
	{
		return !Finder.SearchCandidates.IsEmpty();
	}
	static bool Geometry(UTerCompanionPeekCoverComponent& Finder, UPrimitiveComponent* Component, FTerCompanionPeekCoverResult& Result)
	{
		return Finder.GetCoverGeometry(Component, Result);
	}
	static int32 CacheSize(const UTerCompanionPeekCoverComponent& Finder) { return Finder.GeometryCache.Num(); }
};

namespace TerCompanionCoverTest
{
	struct FFixture
	{
		UWorld* World;
		AActor* Owner;
		AActor* Leader;
		AActor* Threat;
		AActor* Cover;
		UBoxComponent* Box;
		UTerCompanionPeekCoverComponent* Finder;

		AActor* Point(FVector Location)
		{
			AActor* Actor = World->SpawnActor<AActor>();
			USceneComponent* Root = NewObject<USceneComponent>(Actor);
			Actor->AddInstanceComponent(Root);
			Actor->SetRootComponent(Root);
			Root->RegisterComponent();
			Actor->SetActorLocation(Location);
			return Actor;
		}
		FFixture()
		{
			const UWorld::InitializationValues Settings = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
				.RequiresHitProxies(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
			Owner = World->SpawnActor<AActor>();
			USphereComponent* Sphere = NewObject<USphereComponent>(Owner);
			Owner->AddInstanceComponent(Sphere);
			Owner->SetRootComponent(Sphere);
			Sphere->InitSphereRadius(20.0f);
			Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Sphere->SetCollisionResponseToAllChannels(ECR_Block);
			Sphere->RegisterComponent();
			Owner->SetActorLocation(FVector(-200, -150, 100));
			Leader = Point(FVector(-300, -300, 250));
			Threat = Point(FVector(-300, 0, 50));
			Cover = World->SpawnActor<AActor>();
			Box = NewObject<UBoxComponent>(Cover);
			Cover->AddInstanceComponent(Box);
			Cover->SetRootComponent(Box);
			Box->InitBoxExtent(FVector(50, 100, 50));
			Box->SetMobility(EComponentMobility::Static);
			Box->SetWorldLocation(FVector(0, 0, 50));
			Box->SetCollisionObjectType(ECC_WorldStatic);
			Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Box->SetCollisionResponseToAllChannels(ECR_Block);
			Box->RegisterComponent();
			Finder = NewObject<UTerCompanionPeekCoverComponent>(Owner);
			Owner->AddInstanceComponent(Finder);
			Finder->RegisterComponent();
		}
		~FFixture()
		{
			Finder->CancelSearch();
			World->GetOutermost()->SetDirtyFlag(false);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerCompanionCoverBudgetTest, "Ter.Suget.Cover.BudgetAndValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerCompanionCoverBudgetTest::RunTest(const FString& Parameters)
{
	TerCompanionCoverTest::FFixture Fixture;
	auto& Finder = *Fixture.Finder;
	const TArray<AActor*> Threats = { Fixture.Threat };
	Finder.BeginSearch(Fixture.Leader, Threats);
	TestTrue(TEXT("Expired deadline does no query or phase work"), FTerCompanionCoverTestAccess::ExpiredBudgetYields(Finder));
	int32 Slices = 0;
	TestTrue(TEXT("Standard budget terminates without overspending"), FTerCompanionCoverTestAccess::Drain(Finder, 64, 2048, Slices));
	FTerCompanionPeekCoverResult Standard;
	if (!TestTrue(TEXT("Fixture has reachable cover"), Finder.GetSearchResult(Standard))) return false;
	TestTrue(TEXT("Stops before validating every candidate"), FTerCompanionCoverTestAccess::HasUnvalidatedCandidates(Finder));
	TestTrue(TEXT("Debug-off skips candidate strings"), FTerCompanionCoverTestAccess::DebugPreparationSkipped(Finder));
	FString Reason;
	TestTrue(TEXT("Result passes original cover validity policy"), Finder.IsCoverValid(Standard, Fixture.Leader, Threats, false, Reason));
	FVector Previous = Fixture.Owner->GetActorLocation();
	for (const FVector& Waypoint : Standard.MoveWaypoints)
	{
		TestTrue(TEXT("Every committed segment clears the body sweep"), Finder.IsMoveSegmentClear(Previous, Waypoint));
		Previous = Waypoint;
	}
	Finder.BeginSearch(Fixture.Leader, Threats);
	TestTrue(TEXT("One query/operation slices terminate without overspending"), FTerCompanionCoverTestAccess::Drain(Finder, 1, 1, Slices));
	TestTrue(TEXT("Tiny budget spans multiple slices"), Slices > 1);
	FTerCompanionPeekCoverResult Tiny;
	TestTrue(TEXT("Tiny budget still finds cover"), Finder.GetSearchResult(Tiny));
	TestEqual(TEXT("Budget size preserves selected point"), Tiny.HideLocation, Standard.HideLocation);
	TestEqual(TEXT("Budget size preserves waypoint count"), Tiny.MoveWaypoints.Num(), Standard.MoveWaypoints.Num());
	for (int32 Index = 0; Index < FMath::Min(Tiny.MoveWaypoints.Num(), Standard.MoveWaypoints.Num()); ++Index)
		TestEqual(TEXT("Budget size preserves route"), Tiny.MoveWaypoints[Index], Standard.MoveWaypoints[Index]);
	FTerCompanionPeekCoverResult Legacy;
	TestTrue(TEXT("Existing callable remains synchronous"), Finder.FindBestPeekCover(Fixture.Leader, Threats, Legacy));
	TestEqual(TEXT("Compatibility path selects the same point"), Legacy.HideLocation, Standard.HideLocation);

	// Farther threats must still reject a point that only the nearer threat cannot fully see.
	AActor* ExposingThreat = Fixture.Point(Standard.HideLocation + FVector(1000, 0, 50));
	const TArray<AActor*> BothThreats = { Fixture.Threat, ExposingThreat };
	TestFalse(TEXT("Original policy rejects exposure to second threat"), Finder.IsCoverValid(Standard, Fixture.Leader, BothThreats, false, Reason));
	Finder.BeginValidation(Standard, Fixture.Leader, BothThreats, false);
	TestTrue(TEXT("Multi-threat validation terminates"), FTerCompanionCoverTestAccess::Drain(Finder, 1, 1, Slices));
	TestTrue(TEXT("Farther threat is never discarded"), Finder.GetSearchStatus() == ETerCompanionCoverSearchStatus::Failed);
	Finder.BeginValidation(Standard, Fixture.Leader, Threats, false);
	Fixture.Box->SetBoxExtent(FVector(80, 100, 50));
	TestTrue(TEXT("Resized cover validation terminates"), FTerCompanionCoverTestAccess::Drain(Finder, 1, 1, Slices));
	TestTrue(TEXT("In-flight geometry changes are rejected"), Finder.GetSearchStatus() == ETerCompanionCoverSearchStatus::Failed);
	Fixture.Box->SetBoxExtent(FVector(50, 100, 50));
	Finder.BeginSearch(Fixture.Leader, Threats);
	Finder.CancelSearch();
	TestTrue(TEXT("Cancellation returns to idle"), Finder.GetSearchStatus() == ETerCompanionCoverSearchStatus::Idle);
	TestFalse(TEXT("Cancellation exposes no previous result"), Finder.GetSearchResult(Tiny));
	Finder.BeginValidation(Standard, Fixture.Leader, Threats, false);
	Fixture.Cover->Destroy();
	TestTrue(TEXT("Destroyed cover validation terminates"), FTerCompanionCoverTestAccess::Drain(Finder, 1, 1, Slices));
	TestTrue(TEXT("Destroyed cover rejected"), Finder.GetSearchStatus() == ETerCompanionCoverSearchStatus::Failed);
	Finder.BeginSearch(Fixture.Leader, Threats);
	TestTrue(TEXT("No-cover retry terminates"), FTerCompanionCoverTestAccess::Drain(Finder, 1, 1, Slices));
	TestFalse(TEXT("Destroyed cover never reused"), Finder.GetSearchResult(Tiny));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerCompanionCoverCacheTest, "Ter.Suget.Cover.GeometryCache",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerCompanionCoverCacheTest::RunTest(const FString& Parameters)
{
	TerCompanionCoverTest::FFixture Fixture;
	auto& Finder = *Fixture.Finder;
	FTerCompanionPeekCoverResult Original, Reused, Resized, Moved;
	TestTrue(TEXT("Static geometry can be cached"), FTerCompanionCoverTestAccess::Geometry(Finder, Fixture.Box, Original));
	TestTrue(TEXT("Static geometry can be reused"), FTerCompanionCoverTestAccess::Geometry(Finder, Fixture.Box, Reused));
	TestEqual(TEXT("Repeated geometry uses one entry"), FTerCompanionCoverTestAccess::CacheSize(Finder), 1);
	TestEqual(TEXT("Cached footprint preserved"), Reused.HalfExtent, Original.HalfExtent);
	Fixture.Box->SetBoxExtent(FVector(80, 100, 50));
	TestTrue(TEXT("Bounds changes refresh cache"), FTerCompanionCoverTestAccess::Geometry(Finder, Fixture.Box, Resized));
	TestTrue(TEXT("Resized footprint is larger"), Resized.HalfExtent.X > Original.HalfExtent.X);
	Fixture.Box->SetMobility(EComponentMobility::Movable);
	Fixture.Cover->SetActorLocation(FVector(100, 0, 50));
	TestTrue(TEXT("Movable geometry is recalculated"), FTerCompanionCoverTestAccess::Geometry(Finder, Fixture.Box, Moved));
	TestTrue(TEXT("Movable geometry does not use old center"), Moved.CoverCenter != Resized.CoverCenter);
	TestEqual(TEXT("Movable geometry adds no retained cache entry"), FTerCompanionCoverTestAccess::CacheSize(Finder), 1);
	Fixture.Box->SetMobility(EComponentMobility::Static);
	TestTrue(TEXT("Transform change refreshes static cache"), FTerCompanionCoverTestAccess::Geometry(Finder, Fixture.Box, Reused));
	TestEqual(TEXT("Refreshed static center matches live geometry"), Reused.CoverCenter, Moved.CoverCenter);
	return true;
}
#endif
