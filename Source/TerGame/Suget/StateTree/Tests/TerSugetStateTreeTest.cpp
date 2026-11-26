// Copyright Epic Games, Inc. All Rights Reserved.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Suget/TerSugetIdlePlayComponent.h"
#include "Suget/TerSuget.h"
#include "Suget/TerCompanionTags.h"
#include "Suget/TerCompanionMovementComponent.h"
#include "Suget/StateTree/TerSugetStateTreeComponent.h"
#include "Components/SceneComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Suget/Prototype/TerPrototypeTreasure.h"
#include "Player/TerPlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "UI/TargetInfo/TerTargetInfoMessages.h"

struct FTerSugetStateTreeTestAccess
{
	static void ConfigureAssets(ATerSuget& Suget, const ATerSuget& Defaults)
	{
		Suget.StatePresentations = Defaults.StatePresentations;
		Suget.ExcitedNoteMaterial = Defaults.ExcitedNoteMaterial;
		Suget.HitRightAnimation = Defaults.HitRightAnimation;
		Suget.HitLeftAnimation = Defaults.HitLeftAnimation;
		Suget.HitFrontAnimation = Defaults.HitFrontAnimation;
		Suget.IdleBumpAnimation = Defaults.IdleBumpAnimation;
		Suget.IdleBumpBounceAnimation = Defaults.IdleBumpBounceAnimation;
		Suget.GetSugetMesh()->SetSkeletalMeshAsset(Defaults.GetSugetMesh()->GetSkeletalMeshAsset());
		Suget.GetBehaviorStateTree()->BehaviorDefinition = Defaults.GetBehaviorStateTree()->BehaviorDefinition;
	}
	static bool PingRoute(ATerSuget& Suget, FVector Goal, TArray<FVector>& Route,
		int32 QueryLimit = 64, int32 OperationLimit = 2048, int32* Slices = nullptr)
	{
		Route.Reset();
		FHitResult Hit;
		if (Suget.PingComponent->IsPingSegmentClear(Suget.GetActorLocation(), Goal, Hit))
		{
			Route.Add(Goal);
			return true;
		}
		const ETerSugetPingRouteStatus PreviousStatus = Suget.PingComponent->PingRouteStatus;
		Suget.PingComponent->BeginPingRouteSearch(Goal, &Hit);
		int32 Count = 0;
		// Test-only drain: production advances this same state machine once per actor Tick.
		while (Suget.PingComponent->PingRouteSearch.IsActive() && Count < 32768)
		{
			UTerSugetPingComponent::FPingRouteBudget Budget;
			Budget.Queries = QueryLimit;
			Budget.Operations = OperationLimit;
			Budget.Deadline = TNumericLimits<double>::Max();
			Suget.PingComponent->AdvancePingRouteSearch(Budget);
			if (Budget.Queries < 0 || Budget.Operations < 0 || Suget.PingComponent->PingRouteSearch.Nodes.Num() > 128
				|| Suget.PingComponent->PingRouteSearch.Edges.Num() > 8128 || Suget.PingComponent->PingRouteSearch.Pass > 8) return false;
			++Count;
		}
		if (Slices) *Slices = Count;
		const bool bFound = Suget.PingComponent->PingRouteSearch.Phase == UTerSugetPingComponent::EPingRoutePhase::Done;
		if (bFound) Route = Suget.PingComponent->PingRouteSearch.BestRoute;
		Suget.PingComponent->CancelPingRouteSearch();
		Suget.PingComponent->PingRouteStatus = PreviousStatus;
		return bFound;
	}
	static bool ExpiredPingBudgetYields(ATerSuget& Suget)
	{
		const auto Before = Suget.PingComponent->PingRouteSearch.Phase;
		UTerSugetPingComponent::FPingRouteBudget Budget;
		Budget.Deadline = 0.0;
		Suget.PingComponent->AdvancePingRouteSearch(Budget);
		return Suget.PingComponent->PingRouteSearch.Phase == Before && Budget.Queries == 64 && Budget.Operations == 2048;
	}
	static bool ReachPingValidation(ATerSuget& Suget)
	{
		for (int32 Step = 0; Step < 65536 && Suget.PingComponent->PingRouteSearch.IsActive(); ++Step)
		{
			if (Suget.PingComponent->PingRouteSearch.Phase == UTerSugetPingComponent::EPingRoutePhase::Validate) return true;
			UTerSugetPingComponent::FPingRouteBudget Budget;
			Budget.Queries = Budget.Operations = 1;
			Budget.Deadline = TNumericLimits<double>::Max();
			Suget.PingComponent->AdvancePingRouteSearch(Budget);
		}
		return false;
	}
	static bool FinishPendingPingRoute(ATerSuget& Suget)
	{
		for (int32 Slice = 0; Slice < 8192 && Suget.GetPingRouteStatus() == ETerSugetPingRouteStatus::Pending; ++Slice)
			Suget.UpdatePingMovement(1.0f / 60.0f);
		return Suget.GetPingRouteStatus() == ETerSugetPingRouteStatus::Ready;
	}
	static void CheckPingRouteNow(ATerSuget& Suget) { Suget.PingComponent->NextPingRouteCheckAt = 0.0; Suget.UpdatePingMovement(1.0f / 60.0f); }
	static bool PingUsesFinalWaypoint(const ATerSuget& Suget)
	{
		return !Suget.PingComponent->PingWaypoints.IsEmpty() && Suget.PingComponent->PingWaypointIndex == Suget.PingComponent->PingWaypoints.Num() - 1;
	}
	static bool PingSegment(const ATerSuget& Suget, FVector Start, FVector End)
	{
		FHitResult Hit;
		return Suget.PingComponent->IsPingSegmentClear(Start, End, Hit);
	}
	static void Recover(ATerSuget& Suget) { Suget.UpdateFollowStuckRecovery(); }
	static void RecoveryController(ATerSuget& Suget, ATerPlayerController* Controller) { Suget.RegisteredLeaderController = Controller; }
	static bool RecoverNearLeader(ATerSuget& Suget) { return Suget.TeleportNearLeaderOffscreen(); }
	static bool OnScreen(const ATerSuget& Suget, FVector Location) { return Suget.IsVisibleToLeaderCamera(Location, 0.0f); }
	static void BossEncounter(ATerSuget& Suget, APlayerController* Controller)
	{
		FTerBossEncounterMessage Message;
		Message.PlayerController = Controller;
		Suget.HandleBossEncounterStarted(FGameplayTag(), Message);
	}
	static void RecoverDistance(ATerSuget& Suget) { Suget.UpdateFollowDistanceRecovery(); }
	// The test world starts at time zero, so expire the delay instead of backdating the start time.
	static void AgeFarFromLeader(ATerSuget& Suget) { Suget.FollowTeleportDelay = 0.0f; }
	static float TeleportDistance(const ATerSuget& Suget) { return Suget.FollowTeleportDistance; }
	static void AgeActive(ATerSuget& Suget) { Suget.ActiveBehaviorStartedAt = Suget.GetWorld()->GetTimeSeconds() - 2.0; }
	static void SetPolicy(ATerSuget& Suget, FGameplayTag Tag, float Score, float Threshold, bool bInterruptible)
	{
		for (auto& Policy : Suget.BehaviorPolicies)
			if (Policy.BehaviorTag == Tag) { Policy.BasePriority = Score; Policy.SwitchThreshold = Threshold; Policy.bInterruptible = bInterruptible; }
	}
	static auto Stage(const ATerSuget& Suget) { return Suget.IdlePlayComponent->IdleBumpStage; }
	static FVector Follow(const ATerSuget& Suget) { return Suget.GetFollowLocation(); }
	static FVector Front(const ATerSuget& Suget, bool bRight = false)
	{
		return Suget.GetCompanionLeader()->GetActorLocation() +
			(Suget.IdlePlayComponent->IdlePlayForward + Suget.IdlePlayComponent->IdleBumpSide * (bRight ? 1.0f : -1.0f)).GetSafeNormal() * Suget.IdlePlayRadius + FVector(0,0,25);
	}
	static void PositionForStage(ATerSuget& Suget)
	{
		switch (Stage(Suget))
		{
		case ETerSugetIdleStage::HomeApproach:
		case ETerSugetIdleStage::ReturnHome: Suget.SetActorLocation(Follow(Suget)); break;
		case ETerSugetIdleStage::RightApproach: Suget.SetActorLocation(Front(Suget, true)); break;
		case ETerSugetIdleStage::Charge: Suget.SetActorLocation(Suget.GetCompanionLeader()->GetActorLocation() + FVector(0,0,25)); break;
		case ETerSugetIdleStage::GroundApproach: Suget.SetActorLocation(Suget.IdlePlayComponent->IdleGroundLocation); break;
		case ETerSugetIdleStage::Leave: Suget.SetActorLocation(Front(Suget) + (Suget.IdlePlayComponent->IdlePlayForward - Suget.IdlePlayComponent->IdleBumpSide).GetSafeNormal() * 60.0f); break;
		default: Suget.SetActorLocation(Front(Suget)); break;
		}
		Suget.SugetMesh->Stop();
	}
	static void RequestIdleReturn(ATerSuget& Suget) { Suget.IdlePlayComponent->bIdleReturnRequested = true; }
	static int32 Bumps(const ATerSuget& Suget) { return Suget.IdlePlayComponent->IdleBumpCount; }
	static void CheckInterestSight(ATerSuget& Suget) { Suget.UpdateInterestSight(0.21f); }
	static bool CanNotice(const ATerSuget& Suget) { return Suget.CanNoticeInterestSource(); }
	static void BeginReturn(ATerSuget& Suget) { Suget.BeginLastSeenReturn(); }
	static bool Returning(const ATerSuget& Suget) { return Suget.bReturningViaLastSeenLocation; }
	static FVector RememberedGoal(ATerSuget& Suget) { return Suget.GetReturnLocation(); }
	static void RecoveryReady(ATerSuget& Suget) { Suget.EncounterRecoveryReadyAt = Suget.GetWorld()->GetTimeSeconds(); }
	static void ReactionReady(ATerSuget& Suget) { Suget.EncounterStartReactionUntil = Suget.GetWorld()->GetTimeSeconds(); }
	static void Presentation(ATerSuget& Suget) { Suget.UpdateStatePresentation(); }
	static FVector InterestGoal(const ATerSuget& Suget)
	{
		return Suget.GetCurrentInterestLocation() + FVector(Suget.InterestOrbitRadius, 0.0f, Suget.CurrentInterestHeight).RotateAngleAxis(Suget.InterestOrbitAngle, FVector::UpVector);
	}
	static void StopAnimation(ATerSuget& Suget) { Suget.SugetMesh->Stop(); }
	static int32 InterestClip(const ATerSuget& Suget) { return Suget.InterestAnimationIndex; }
	static void HitReaction(ATerSuget& Suget, bool bActive) { Suget.HitReactionUntil = bActive ? Suget.GetWorld()->GetTimeSeconds() + 1.0 : 0.0; }
	static void DistractionReady(ATerSuget& Suget) { Suget.DistractionReadyAt = Suget.GetWorld()->GetTimeSeconds(); }
	static void StartledReady(ATerSuget& Suget) { Suget.StartledReadyAt = Suget.GetWorld()->GetTimeSeconds(); }
	static FName ActiveRequest(const ATerSuget& Suget) { return Suget.ActiveBehaviorRequest.RequestId; }
	static void ReactToHit(ATerSuget& Suget) { Suget.PlayPlayerHitReaction(Suget.GetActorLocation() + FVector(100,0,0), true); }
};

namespace
{
	struct FSugetTreeFixture
	{
		UWorld* World = nullptr;
		AActor* Leader = nullptr;
		ATerSuget* Suget = nullptr;
		FSugetTreeFixture()
		{
			const UWorld::InitializationValues Settings = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
				.RequiresHitProxies(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Settings);
			Leader = World->SpawnActor<ACharacter>();
			Leader->SetActorLocation(FVector(0,0,100));
			UClass* SugetClass = LoadClass<ATerSuget>(nullptr, TEXT("/Game/Ter/Suget/BP_SugetBot.BP_SugetBot_C"));
			check(SugetClass);
			Suget = World->SpawnActor<ATerSuget>();
			FTerSugetStateTreeTestAccess::ConfigureAssets(*Suget, *GetDefault<ATerSuget>(SugetClass));
			Suget->SetCompanionLeader(Leader);
			Suget->SetActorLocation(FTerSugetStateTreeTestAccess::Follow(*Suget));
			Suget->SetActorTickEnabled(false);
			Suget->GetCompanionMovement()->SetComponentTickEnabled(false);
			Request(TEXT("Suget.Follow"), TerCompanionTags::Behavior_Follow);
			Suget->GetBehaviorStateTree()->StartBehavior();
		}
		~FSugetTreeFixture()
		{
			Suget->GetBehaviorStateTree()->StopLogic(TEXT("Automation complete"));
			UPackage* Package = World->GetPackage();
			World->DestroyWorld(false);
			Package->SetDirtyFlag(false);
		}
		void Request(FName Id, FGameplayTag Tag)
		{
			FTerCompanionBehaviorRequest Request;
			Request.RequestId = Id;
			Request.BehaviorTag = Tag;
			Suget->SubmitBehaviorRequest(Request);
		}
		void Select() { Suget->GetBehaviorStateTree()->SelectBehavior(); }
		void Step(float Delta = 0.21f) { Select(); Suget->GetBehaviorStateTree()->TickBehavior(Delta); FTerSugetStateTreeTestAccess::Presentation(*Suget); }
		bool HasState(FName Name) const { return Suget->GetBehaviorStateTree()->GetBehaviorStates().Contains(Name); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetPingTest, "Ter.Suget.Ping.MoveHoldRetarget", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetPingTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	const FVector Ping(1000, 0, 100);
	const FVector Goal = Ping + FVector(0, 0, 80);
	TestFalse(TEXT("Empty normal rejects a command"), F.Suget->MoveToPing(Ping, FVector::ZeroVector));
	TestFalse(TEXT("Invalid command does not stop follow"), F.Suget->GetBehaviorStateTree()->IsPaused());
	TestTrue(TEXT("Surface ping accepted"), F.Suget->MoveToPing(Ping, FVector::UpVector));
	TestTrue(TEXT("Command pauses autonomous behavior"), F.Suget->GetBehaviorStateTree()->IsPaused());
	UTerCompanionMovementComponent* Movement = F.Suget->GetCompanionMovement();
	F.Suget->Tick(1.0f);
	TestTrue(TEXT("Flying bot looks at the surface ping, including pitch"),
		FVector::DotProduct(F.Suget->GetVisualRoot()->GetForwardVector(),
			(Ping - F.Suget->GetActorLocation()).GetSafeNormal()) > 0.99f);
	for (int32 Frame = 0; Frame < 600 && !Movement->IsAtPreciseLocation(Goal); ++Frame)
	{
		F.Suget->Tick(1.0f / 60.0f);
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	TestTrue(TEXT("Collision-aware flight reaches surface clearance goal"), Movement->IsAtPreciseLocation(Goal));
	F.Leader->SetActorLocation(FVector(-2000, 0, 100));
	F.Request(TEXT("Suget.Investigate"), TerCompanionTags::Behavior_Investigate);
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		F.Suget->Tick(1.0f / 60.0f);
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	TestTrue(TEXT("Leader movement and interest cannot pull bot away"), Movement->IsAtPreciseLocation(Goal));
	TestFalse(TEXT("Arrival clears the movement goal"), Movement->HasMoveGoal());
	FVector LeaderEyes;
	FRotator LeaderEyeRotation;
	F.Leader->GetActorEyesViewPoint(LeaderEyes, LeaderEyeRotation);
	TestTrue(TEXT("Waiting bot turns toward the character's eyes"),
		FVector::DotProduct(F.Suget->GetVisualRoot()->GetForwardVector(),
			(LeaderEyes - F.Suget->GetActorLocation()).GetSafeNormal()) > 0.99f);
	TestTrue(TEXT("Ping remains after arrival"), F.Suget->HasPingDestination());
	F.Leader->SetActorLocation(FVector(0, 0, 100));
	const FVector NextPing(1200, 300, 100);
	TestTrue(TEXT("New ping replaces the destination"), F.Suget->MoveToPing(NextPing, FVector::UpVector));
	TestTrue(TEXT("Marker follows the replacement ping"), F.Suget->GetPingLocation().Equals(NextPing));
	TestTrue(TEXT("Retarget starts movement again"), Movement->HasMoveGoal());
	F.Suget->RecallToLeader();
	TestFalse(TEXT("Recall removes the ping marker"), F.Suget->HasPingDestination());
	TestFalse(TEXT("Recall resumes autonomous behavior"), F.Suget->GetBehaviorStateTree()->IsPaused());
	TestTrue(TEXT("Recall selects the return behavior"), F.HasState(TEXT("ReturnService")));
	F.Suget->Tick(1.0f / 60.0f);
	TestTrue(TEXT("Recall starts flying back"), Movement->HasMoveGoal());
	TestTrue(TEXT("A new ping can interrupt return"), F.Suget->MoveToPing(NextPing, FVector::UpVector));
	const FVector AirPing(500, 500, 600);
	TestTrue(TEXT("Air ping accepts no surface normal"), F.Suget->MoveToPing(AirPing, FVector::ZeroVector, false));
	F.Suget->SetActorLocation(AirPing);
	F.Suget->Tick(1.0f / 60.0f);
	TestFalse(TEXT("Air ping arrives without surface clearance"), Movement->HasMoveGoal());
	TestTrue(TEXT("Distant air ping is clamped"), F.Suget->MoveToPing(FVector(10000, 0, 100), FVector::ZeroVector, false));
	const FVector Boundary(3000, 0, 100);
	TestTrue(TEXT("Clamped marker is exactly 30m from the leader"), F.Suget->GetPingLocation().Equals(Boundary));
	F.Suget->SetActorLocation(Boundary);
	F.Suget->Tick(1.0f / 60.0f);
	TestFalse(TEXT("Boundary destination has no extra clearance offset"), Movement->HasMoveGoal());
	const FVector DistantSurface(4500, 0, 100);
	TestTrue(TEXT("Surface ping beyond 30m is accepted"), F.Suget->MoveToPing(DistantSurface, FVector::UpVector));
	TestTrue(TEXT("Surface ping stays on the structure instead of the 30m sphere"), F.Suget->GetPingLocation().Equals(DistantSurface));
	F.Suget->SetActorLocation(DistantSurface + FVector(0, 0, 80));
	F.Suget->Tick(1.0f / 60.0f);
	TestFalse(TEXT("Distant surface destination retains clearance above the structure"), Movement->HasMoveGoal());
	F.Suget->SetCompanionLeader(nullptr);
	TestFalse(TEXT("Leader removal clears the command"), F.Suget->HasPingDestination());
	TestFalse(TEXT("Leader removal resumes behavior"), F.Suget->GetBehaviorStateTree()->IsPaused());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetPingRouteTest, "Ter.Suget.Ping.ObstacleRoute", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetPingRouteTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	const FVector Start(-500, 0, 200);
	const FVector Goal(500, 0, 200);
	F.Suget->SetActorLocation(Start);
	TArray<FVector> Route;
	TestTrue(TEXT("Open air has a direct route"), FTerSugetStateTreeTestAccess::PingRoute(*F.Suget, Goal, Route));
	TestEqual(TEXT("Open air needs only the destination"), Route.Num(), 1);
	AActor* Wall = F.World->SpawnActor<AActor>();
	UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(30, 250, 250));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->RegisterComponent();
	Wall->SetActorLocation(FVector(0, 0, 200));
	TestFalse(TEXT("Wall blocks the direct flight"), FTerSugetStateTreeTestAccess::PingSegment(*F.Suget, Start, Goal));
	TestTrue(TEXT("Flight planner finds a route around the wall"), FTerSugetStateTreeTestAccess::PingRoute(*F.Suget, Goal, Route));
	TestTrue(TEXT("Obstacle route contains a detour"), Route.Num() > 1);
	const TArray<FVector> BaselineRoute = Route;
	int32 Slices = 0;
	TestTrue(TEXT("Single-query slices still find the route"),
		FTerSugetStateTreeTestAccess::PingRoute(*F.Suget, Goal, Route, 1, 16, &Slices));
	TestTrue(TEXT("Small budgets force multiple slices without exceeding either budget"), Slices > 1);
	TestTrue(TEXT("Yielding preserves the route and node ordering"), Route == BaselineRoute);
	FVector Previous = Start;
	for (const FVector& Point : Route)
	{
		TestTrue(TEXT("Every planned segment clears the flying body"), FTerSugetStateTreeTestAccess::PingSegment(*F.Suget, Previous, Point));
		Previous = Point;
	}
	TestTrue(TEXT("Detour still ends at the original ping"), Previous.Equals(Goal));
	AActor* SecondWall = F.World->SpawnActor<AActor>();
	UBoxComponent* SecondBox = NewObject<UBoxComponent>(SecondWall);
	SecondWall->SetRootComponent(SecondBox);
	SecondBox->SetBoxExtent(FVector(30, 250, 250));
	SecondBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SecondBox->SetCollisionResponseToAllChannels(ECR_Block);
	SecondBox->RegisterComponent();
	SecondWall->SetActorLocation(FVector(250, -150, 200));
	TestTrue(TEXT("Planner handles a second wall on the route"), FTerSugetStateTreeTestAccess::PingRoute(*F.Suget, Goal, Route));
	Previous = Start;
	for (const FVector& Point : Route)
	{
		TestTrue(TEXT("Multi-obstacle route clears both walls"), FTerSugetStateTreeTestAccess::PingSegment(*F.Suget, Previous, Point));
		Previous = Point;
	}
	TestTrue(TEXT("Ping accepts the obstacle route"), F.Suget->MoveToPing(Goal, FVector::ZeroVector, false));
	UTerCompanionMovementComponent* Movement = F.Suget->GetCompanionMovement();
	for (int32 Frame = 0; Frame < 900 && !Movement->IsAtPreciseLocation(Goal); ++Frame)
	{
		F.Suget->Tick(1.0f / 60.0f);
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	TestTrue(TEXT("Bot follows the detour and reaches the ping"), Movement->IsAtPreciseLocation(Goal));
	const FVector PreviousPing = F.Suget->GetPingLocation();
	TestFalse(TEXT("A destination inside solid geometry is rejected"), F.Suget->MoveToPing(Wall->GetActorLocation(), FVector::ZeroVector, false));
	TestTrue(TEXT("Rejected destination preserves the previous command"), F.Suget->GetPingLocation().Equals(PreviousPing));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetPingShortRouteTest, "Ter.Suget.Ping.NearbyEdgesAndShortcut", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetPingShortRouteTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	const FVector Start(-100, 0, 200);
	const FVector Goal(100, 0, 200);
	F.Suget->SetActorLocation(Start);
	AActor* Wall = F.World->SpawnActor<AActor>();
	UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(20, 2000, 100));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->RegisterComponent();
	Wall->SetActorLocation(FVector(0, 0, 200));
	TArray<FVector> Route;
	TestTrue(TEXT("Wide low wall has a nearby route"), FTerSugetStateTreeTestAccess::PingRoute(*F.Suget, Goal, Route));
	FVector Previous = Start;
	float Length = 0.0f;
	for (const FVector& Point : Route)
	{
		Length += FVector::Dist(Previous, Point);
		TestTrue(TEXT("Nearby route clears the flying body"), FTerSugetStateTreeTestAccess::PingSegment(*F.Suget, Previous, Point));
		TestTrue(TEXT("Route does not visit the far ends of the wide wall"), FMath::Abs(Point.Y) < 300.0f);
		Previous = Point;
	}
	TestTrue(TEXT("Wide wall detour stays below 6m instead of exceeding 40m"), Length < 600.0f);
	TestTrue(TEXT("Nearby route reaches the original goal"), Previous.Equals(Goal));
	TestTrue(TEXT("Ping accepts the nearby route"), F.Suget->MoveToPing(Goal, FVector::ZeroVector, false));
	TestTrue(TEXT("Obstructed command starts pending"), F.Suget->GetPingRouteStatus() == ETerSugetPingRouteStatus::Pending);
	TestTrue(TEXT("Budgeted command eventually has a route"), FTerSugetStateTreeTestAccess::FinishPendingPingRoute(*F.Suget));
	FTerSugetStateTreeTestAccess::CheckPingRouteNow(*F.Suget);
	TestFalse(TEXT("Shortcut cannot pass through the wall"), FTerSugetStateTreeTestAccess::PingUsesFinalWaypoint(*F.Suget));
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	for (int32 Slice = 0; Slice < 128 && !FTerSugetStateTreeTestAccess::PingUsesFinalWaypoint(*F.Suget); ++Slice)
		FTerSugetStateTreeTestAccess::CheckPingRouteNow(*F.Suget);
	TestTrue(TEXT("Opening the path skips obsolete waypoints within budgeted updates"), FTerSugetStateTreeTestAccess::PingUsesFinalWaypoint(*F.Suget));
	F.Suget->SetActorLocation(Goal);
	F.Suget->Tick(1.0f / 60.0f);
	TestFalse(TEXT("Shortcut still stops at the final destination"), F.Suget->GetCompanionMovement()->HasMoveGoal());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetPingPlanningCancelTest, "Ter.Suget.Ping.PendingCancellation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetPingPlanningCancelTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	const FVector Start(-500, 0, 200);
	const FVector Goal(500, 0, 200);
	F.Suget->SetActorLocation(Start);
	AActor* Wall = F.World->SpawnActor<AActor>();
	UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(30, 250, 250));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->RegisterComponent();
	Wall->SetActorLocation(FVector(0, 0, 200));
	TestTrue(TEXT("Obstructed command is accepted without draining the planner"), F.Suget->MoveToPing(Goal, FVector::ZeroVector, false));
	TestTrue(TEXT("Accepted command has explicit pending status"), F.Suget->GetPingRouteStatus() == ETerSugetPingRouteStatus::Pending);
	TestTrue(TEXT("Expired time budget leaves search suspended without queries"), FTerSugetStateTreeTestAccess::ExpiredPingBudgetYields(*F.Suget));
	TestFalse(TEXT("No movement into an unresolved route"), F.Suget->GetCompanionMovement()->HasMoveGoal());
	F.Suget->RecallToLeader();
	TestFalse(TEXT("Recall clears the pending command"), F.Suget->HasPingDestination());
	TestTrue(TEXT("Recall cancels the search status"), F.Suget->GetPingRouteStatus() == ETerSugetPingRouteStatus::None);
	F.Suget->Tick(1.0f / 60.0f);
	TestFalse(TEXT("Canceled search cannot reinstall the ping"), F.Suget->HasPingDestination());
	F.Suget->MoveToPing(Goal, FVector::ZeroVector, false);
	const FVector Replacement(-500, 300, 200);
	TestTrue(TEXT("A direct retarget is accepted immediately"), F.Suget->MoveToPing(Replacement, FVector::ZeroVector, false));
	TestTrue(TEXT("Direct retarget is ready in the command call"), F.Suget->GetPingRouteStatus() == ETerSugetPingRouteStatus::Ready);
	for (int32 Frame = 0; Frame < 10; ++Frame) F.Suget->Tick(1.0f / 60.0f);
	TestTrue(TEXT("Old search cannot replace the new marker"), F.Suget->GetPingLocation().Equals(Replacement));
	F.Suget->MoveToPing(Goal, FVector::ZeroVector, false);
	TestTrue(TEXT("Planner yields before live route validation"), FTerSugetStateTreeTestAccess::ReachPingValidation(*F.Suget));
	AActor* NewObstacle = F.World->SpawnActor<AActor>();
	UBoxComponent* GoalBox = NewObject<UBoxComponent>(NewObstacle);
	NewObstacle->SetRootComponent(GoalBox);
	GoalBox->SetBoxExtent(FVector(100));
	GoalBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	GoalBox->SetCollisionResponseToAllChannels(ECR_Block);
	GoalBox->RegisterComponent();
	NewObstacle->SetActorLocation(Goal);
	TestFalse(TEXT("A route blocked during planning is not committed"), FTerSugetStateTreeTestAccess::FinishPendingPingRoute(*F.Suget));
	TestTrue(TEXT("Rejected live validation has explicit failed status"), F.Suget->GetPingRouteStatus() == ETerSugetPingRouteStatus::Failed);
	TestFalse(TEXT("Failed initial planning leaves no unsafe move goal"), F.Suget->GetCompanionMovement()->HasMoveGoal());
	GoalBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	F.Suget->MoveToPing(Goal, FVector::ZeroVector, false);
	F.Suget->SetCompanionLeader(nullptr);
	TestFalse(TEXT("Leader change clears a pending command"), F.Suget->HasPingDestination());
	TestTrue(TEXT("Leader change cancels planning"), F.Suget->GetPingRouteStatus() == ETerSugetPingRouteStatus::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetTreeArbitrationTest, "Ter.Suget.StateTree.Arbitration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetTreeArbitrationTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	TestTrue(TEXT("Compiled StateTree starts"), F.Suget->GetBehaviorStateTree()->IsRunning());
	TestTrue(TEXT("Default follow selected"), F.HasState(TEXT("Follow")));
	F.Request(TEXT("Suget.Investigate"), TerCompanionTags::Behavior_Investigate);
	F.Select();
	TestTrue(TEXT("Interest outranks follow"), F.HasState(TEXT("Investigate")));
	F.Request(TEXT("Suget.Frightened"), TerCompanionTags::Behavior_Frightened);
	F.Select();
	TestTrue(TEXT("Interest minimum active time is preserved"), F.HasState(TEXT("Investigate")));
	FTerSugetStateTreeTestAccess::AgeActive(*F.Suget);
	F.Select();
	TestTrue(TEXT("Threat wins after minimum hold"), F.HasState(TEXT("Frightened")));
	F.Suget->RemoveBehaviorRequest(TEXT("Suget.Frightened"));
	F.Select();
	TestTrue(TEXT("Removing active request resumes pending interest"), F.HasState(TEXT("Investigate")));
	FTerSugetStateTreeTestAccess::AgeActive(*F.Suget);
	FTerSugetStateTreeTestAccess::SetPolicy(*F.Suget, TerCompanionTags::Behavior_ReturnToOwner, 53.0f, 5.0f, true);
	F.Request(TEXT("Suget.ReturnToOwner"), TerCompanionTags::Behavior_ReturnToOwner);
	F.Select();
	TestTrue(TEXT("Switch threshold prevents small priority difference"), F.HasState(TEXT("Investigate")));
	FTerSugetStateTreeTestAccess::SetPolicy(*F.Suget, TerCompanionTags::Behavior_ReturnToOwner, 60.0f, 5.0f, true);
	FTerSugetStateTreeTestAccess::SetPolicy(*F.Suget, TerCompanionTags::Behavior_Investigate, 50.0f, 5.0f, false);
	F.Select();
	TestTrue(TEXT("Noninterruptible policy is respected"), F.HasState(TEXT("Investigate")));
	FTerSugetStateTreeTestAccess::SetPolicy(*F.Suget, TerCompanionTags::Behavior_Investigate, 50.0f, 5.0f, true);
	F.Select();
	TestTrue(TEXT("Return to owner wins when interruptible"), F.HasState(TEXT("ReturnService")));
	F.Request(TEXT("SecondReturn"), TerCompanionTags::Behavior_ReturnToOwner);
	F.Suget->RemoveBehaviorRequest(TEXT("Suget.ReturnToOwner"));
	F.Select();
	TestEqual(TEXT("Reselection in the same behavior activates replacement request"), FTerSugetStateTreeTestAccess::ActiveRequest(*F.Suget), FName(TEXT("SecondReturn")));
	F.Suget->GetBehaviorStateTree()->PauseLogic(TEXT("Customization"));
	F.Request(TEXT("Suget.Frightened"), TerCompanionTags::Behavior_Frightened);
	F.Step();
	TestTrue(TEXT("Paused tree does not consume new behavior"), F.HasState(TEXT("ReturnService")));
	F.Suget->GetBehaviorStateTree()->ResumeLogic(TEXT("Customization finished"));
	F.Select();
	TestTrue(TEXT("Resume evaluates pending threat"), F.HasState(TEXT("Frightened")));
	TestFalse(TEXT("Pawn-driven StateTree has no independent component tick"), F.Suget->GetBehaviorStateTree()->IsComponentTickEnabled());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetTreeIdleTest, "Ter.Suget.StateTree.IdleSequence", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetTreeIdleTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	F.Request(TEXT("Suget.IdlePlay"), TerCompanionTags::Behavior_IdlePlay);
	F.Select();
	TestTrue(TEXT("Idle sequence enters HomeApproach"), F.HasState(TEXT("HomeApproach")));
	TArray<ETerSugetIdleStage> Visited;
	for (int32 Step = 0; Step < 80 && FTerSugetStateTreeTestAccess::Stage(*F.Suget) != ETerSugetIdleStage::GroundPlay; ++Step)
	{
		Visited.Add(FTerSugetStateTreeTestAccess::Stage(*F.Suget));
		FTerSugetStateTreeTestAccess::PositionForStage(*F.Suget);
		F.Step(1.1f);
	}
	TestEqual(TEXT("Original four bump contacts preserved"), FTerSugetStateTreeTestAccess::Bumps(*F.Suget), 4);
	TestTrue(TEXT("First retreat enters dazed watch"), Visited.Contains(ETerSugetIdleStage::DazedWatch));
	TestTrue(TEXT("Double-bump sequence enters bounce"), Visited.Contains(ETerSugetIdleStage::Bounce));
	TestTrue(TEXT("Glance and final sad sequence retained"), Visited.Contains(ETerSugetIdleStage::GlanceHold) && Visited.Contains(ETerSugetIdleStage::SadWatch));
	TestTrue(TEXT("Ground play remains active until input"), F.HasState(TEXT("GroundPlay")));
	F.Step(2.0f);
	TestTrue(TEXT("Ground play does not finish on its own"), F.HasState(TEXT("GroundPlay")));
	FTerSugetStateTreeTestAccess::RequestIdleReturn(*F.Suget);
	F.Select();
	TestTrue(TEXT("Input transitions directly to ReturnHome"), F.HasState(TEXT("ReturnHome")));
	FTerSugetStateTreeTestAccess::PositionForStage(*F.Suget);
	F.Step();
	TestTrue(TEXT("Completed return resumes follow"), F.HasState(TEXT("Follow")));
	TestEqual(TEXT("Idle action is cleared on exit"), F.Suget->GetIdlePlayAction(), ETerSugetIdlePlay::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetTreeMemoryTest, "Ter.Suget.StateTree.ReturnMemory", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetTreeMemoryTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	F.Suget->SetActorLocation(FTerSugetStateTreeTestAccess::Follow(*F.Suget) + FVector(-200,0,0));
	F.Step();
	const FVector Remembered = FTerSugetStateTreeTestAccess::RememberedGoal(*F.Suget);
	TestTrue(TEXT("Visible leader supplies waiting goal"), Remembered.Equals(FTerSugetStateTreeTestAccess::Follow(*F.Suget)));
	AActor* Wall = F.World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(20,500,500));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Box->RegisterComponent();
	Wall->SetActorLocation(FVector(300,0,150));
	F.Leader->SetActorLocation(FVector(600,0,100));
	F.Step();
	TestTrue(TEXT("Hidden leader does not overwrite memory"), FTerSugetStateTreeTestAccess::RememberedGoal(*F.Suget).Equals(Remembered));
	F.Suget->SetActorLocation(Remembered);
	F.Step();
	TestTrue(TEXT("Arrival at old goal waits while leader remains hidden"), FTerSugetStateTreeTestAccess::Returning(*F.Suget));
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	F.Step();
	TestTrue(TEXT("Sight reacquisition refreshes waiting position"), FTerSugetStateTreeTestAccess::RememberedGoal(*F.Suget).Equals(FTerSugetStateTreeTestAccess::Follow(*F.Suget)));
	F.Suget->SetActorLocation(FTerSugetStateTreeTestAccess::Follow(*F.Suget) + FVector(0,60.1,0));
	F.Step();
	TestTrue(TEXT("Outside 60cm keeps return mode"), FTerSugetStateTreeTestAccess::Returning(*F.Suget));
	F.Suget->SetActorLocation(FTerSugetStateTreeTestAccess::Follow(*F.Suget) + FVector(0,59.9,0));
	F.Step();
	TestFalse(TEXT("Within 60cm of waiting position finishes return"), FTerSugetStateTreeTestAccess::Returning(*F.Suget));
	TestTrue(TEXT("Waiting position threshold differs from character-center distance"), FVector::Dist(F.Suget->GetActorLocation(), F.Leader->GetActorLocation()) > 60.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetTreeReturnSteeringTest, "Ter.Suget.StateTree.ReturnSteering", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetTreeReturnSteeringTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	F.Suget->SetActorLocation(FTerSugetStateTreeTestAccess::Follow(*F.Suget) + FVector(-1000,0,0));
	UTerCompanionMovementComponent* Movement = F.Suget->GetCompanionMovement();
	Movement->Velocity = FVector(0,700,0);
	F.Step();
	TestTrue(TEXT("Far follow uses remembered return"), FTerSugetStateTreeTestAccess::Returning(*F.Suget));
	FVector Direction = (FTerSugetStateTreeTestAccess::RememberedGoal(*F.Suget) - F.Suget->GetActorLocation()).GetSafeNormal();
	Movement->TickComponent(0.01f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Return removes lateral momentum even far from arrival"), FVector::DotProduct(Movement->Velocity.GetSafeNormal(), Direction) > 0.999f);
	TestTrue(TEXT("Return retains forward movement"), Movement->Velocity.Size() > 0.0f);
	F.Leader->SetActorLocation(F.Leader->GetActorLocation() + FVector(0,-1000,0));
	F.Step();
	Direction = (FTerSugetStateTreeTestAccess::RememberedGoal(*F.Suget) - F.Suget->GetActorLocation()).GetSafeNormal();
	Movement->TickComponent(0.01f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Updated sight goal turns return immediately toward the new direction"), FVector::DotProduct(Movement->Velocity.GetSafeNormal(), Direction) > 0.999f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetTreeStuckRecoveryTest, "Ter.Suget.StateTree.StuckRecovery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetTreeStuckRecoveryTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	F.Leader->SetActorLocation(FVector(1000,500,100));
	F.Suget->SetActorLocation(FVector(-555,0,100));
	AActor* Wall = F.World->SpawnActor<AActor>();
	UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(20,500,500));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Block);
	Box->RegisterComponent();
	Wall->SetActorLocation(FVector(-500,0,100));
	UTerCompanionMovementComponent* Movement = F.Suget->GetCompanionMovement();
	Movement->SetComponentTickEnabled(true);
	Movement->SetBurstMoveGoal(FVector(1000,0,100));
	Movement->Velocity = FVector(400,0,0);
	for (int32 Tick = 0; Tick < 18; ++Tick) Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Blocked sweeps accumulate despite a high commanded velocity"), Movement->GetBlockedMoveSeconds() >= 1.7f);
	const FVector StuckLocation = F.Suget->GetActorLocation();
	FTerSugetStateTreeTestAccess::Recover(*F.Suget);
	TestTrue(TEXT("Under two seconds does not teleport"), F.Suget->GetActorLocation().Equals(StuckLocation));
	F.Request(TEXT("Suget.Investigate"), TerCompanionTags::Behavior_Investigate);
	F.Select();
	FTerSugetStateTreeTestAccess::Recover(*F.Suget);
	TestTrue(TEXT("Interest clears follow recovery accumulation"), Movement->GetBlockedMoveSeconds() == 0.0f);
	TestTrue(TEXT("Interest never teleports"), F.Suget->GetActorLocation().Equals(StuckLocation));
	F.Suget->RemoveBehaviorRequest(TEXT("Suget.Investigate"));
	F.Select();
	ATerPlayerController* Controller = F.World->SpawnActor<ATerPlayerController>();
	FTerSugetStateTreeTestAccess::RecoveryController(*F.Suget, Controller);
	// The bare test world spawns no camera manager for controllers.
	if (!Controller->PlayerCameraManager) Controller->SpawnPlayerCameraManager();
	if (!TestNotNull(TEXT("Leader controller has a camera"), Controller->PlayerCameraManager.Get())) return false;
	const FVector CameraLocation = Controller->PlayerCameraManager->GetCameraLocation();
	const FVector CameraForward = Controller->PlayerCameraManager->GetCameraRotation().Vector();
	TestTrue(TEXT("A clear spot ahead of the camera is on screen"), FTerSugetStateTreeTestAccess::OnScreen(*F.Suget, CameraLocation + CameraForward * 300.0f));
	TestFalse(TEXT("A spot behind the camera is off screen"), FTerSugetStateTreeTestAccess::OnScreen(*F.Suget, CameraLocation - CameraForward * 300.0f));
	for (int32 Tick = 0; Tick < 21; ++Tick) Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	FTerSugetStateTreeTestAccess::Recover(*F.Suget);
	TestFalse(TEXT("Two seconds of blocked follow triggers recovery"), F.Suget->GetActorLocation().Equals(StuckLocation));
	TestFalse(TEXT("Recovery lands off the player's screen"), FTerSugetStateTreeTestAccess::OnScreen(*F.Suget, F.Suget->GetActorLocation()));
	TestTrue(TEXT("Recovery lands near the player"), F.Suget->GetDistanceTo(F.Leader) <= 900.0f);
	TestTrue(TEXT("Recovery clears velocity"), Movement->Velocity.IsNearlyZero());
	TestFalse(TEXT("Recovery clears the stale movement goal"), Movement->HasMoveGoal());
	TestTrue(TEXT("Recovery resets blockage time"), Movement->GetBlockedMoveSeconds() == 0.0f);
	const FVector RecoveredLocation = F.Suget->GetActorLocation();
	Box->SetBoxExtent(FVector(1000,1000,1000));
	Wall->SetActorLocation(F.Leader->GetActorLocation());
	TestFalse(TEXT("Obstructed space around the player refuses teleport"), FTerSugetStateTreeTestAccess::RecoverNearLeader(*F.Suget));
	TestTrue(TEXT("Unsafe candidates preserve current position"), F.Suget->GetActorLocation().Equals(RecoveredLocation));
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Movement->SetSoftMoveGoal(RecoveredLocation + FVector(10,0,0), 250.0f);
	Movement->Velocity = FVector(20,0,0);
	for (int32 Tick = 0; Tick < 25; ++Tick) Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Normal near-arrival slowdown is not blockage"), Movement->GetBlockedMoveSeconds() == 0.0f);
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetBoxExtent(FVector(20,500,500));
	Wall->SetActorLocation(FVector(-500,0,100));
	F.Suget->SetActorLocation(FVector(-555,0,100));
	// A tiny lateral component yields a near-zero slide, as when pushing straight into an invisible wall.
	Movement->SetBurstMoveGoal(FVector(1000,0.001f,100));
	for (int32 Tick = 0; Tick < 18; ++Tick) Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("A head-on slide does not hide the blocking sweep"), Movement->GetBlockedMoveSeconds() >= 1.7f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetTreeDistanceRecoveryTest, "Ter.Suget.StateTree.DistanceRecovery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetTreeDistanceRecoveryTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	const float Far = FTerSugetStateTreeTestAccess::TeleportDistance(*F.Suget) + 500.0f;
	const FVector FarLocation = F.Leader->GetActorLocation() + FVector(Far, 0, 0);
	auto IsNearLeader = [&F]() { return F.Suget->GetDistanceTo(F.Leader) < 400.0f; };
	F.Select();
	F.Suget->SetActorLocation(FarLocation);
	FTerSugetStateTreeTestAccess::RecoverDistance(*F.Suget);
	TestTrue(TEXT("Following far away waits for the delay"), F.Suget->GetActorLocation().Equals(FarLocation));
	FTerSugetStateTreeTestAccess::AgeFarFromLeader(*F.Suget);
	FTerSugetStateTreeTestAccess::RecoverDistance(*F.Suget);
	TestTrue(TEXT("Delayed distance recovery lands near the player"), IsNearLeader());
	TestTrue(TEXT("Distance recovery lands behind the player"),
		FVector::DotProduct(F.Suget->GetActorLocation() - F.Leader->GetActorLocation(), F.Leader->GetActorForwardVector()) < 0.0f);
	TestFalse(TEXT("Distance recovery clears the stale movement goal"), F.Suget->GetCompanionMovement()->HasMoveGoal());

	F.Suget->SetActorLocation(FarLocation);
	F.Request(TEXT("Suget.Investigate"), TerCompanionTags::Behavior_Investigate);
	F.Select();
	FTerSugetStateTreeTestAccess::AgeFarFromLeader(*F.Suget);
	FTerSugetStateTreeTestAccess::RecoverDistance(*F.Suget);
	TestTrue(TEXT("Interest never teleports"), F.Suget->GetActorLocation().Equals(FarLocation));
	F.Suget->RemoveBehaviorRequest(TEXT("Suget.Investigate"));
	F.Select();
	FTerSugetStateTreeTestAccess::RecoverDistance(*F.Suget);
	TestTrue(TEXT("Following after interest teleports without the delay"), IsNearLeader());

	F.Suget->SetActorLocation(FarLocation);
	F.Suget->NotifyEncounterStarted(F.World->SpawnActor<AActor>(), FarLocation, true);
	FTerSugetStateTreeTestAccess::AgeFarFromLeader(*F.Suget);
	FTerSugetStateTreeTestAccess::RecoverDistance(*F.Suget);
	TestTrue(TEXT("Combat never teleports"), F.Suget->GetActorLocation().Equals(FarLocation));
	ATerPlayerController* Controller = F.World->SpawnActor<ATerPlayerController>();
	FTerSugetStateTreeTestAccess::RecoveryController(*F.Suget, Controller);
	FTerSugetStateTreeTestAccess::BossEncounter(*F.Suget, F.World->SpawnActor<ATerPlayerController>());
	TestTrue(TEXT("Another player's boss fight is ignored"), F.Suget->GetActorLocation().Equals(FarLocation));
	FTerSugetStateTreeTestAccess::BossEncounter(*F.Suget, Controller);
	TestTrue(TEXT("Entering a boss fight from far away teleports even in combat"), F.Suget->GetDistanceTo(F.Leader) <= 900.0f);
	TestFalse(TEXT("Boss fight teleport lands off the player's screen"), FTerSugetStateTreeTestAccess::OnScreen(*F.Suget, F.Suget->GetActorLocation()));
	const FVector NearLocation = F.Suget->GetActorLocation();
	FTerSugetStateTreeTestAccess::BossEncounter(*F.Suget, Controller);
	TestTrue(TEXT("Entering a boss fight nearby keeps the position"), F.Suget->GetActorLocation().Equals(NearLocation));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetTreeEncounterRecoveryTest, "Ter.Suget.StateTree.EncounterRecovery", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetTreeEncounterRecoveryTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	F.Suget->SetActorLocation(FVector(800,0,160));
	AActor* Threat = F.World->SpawnActor<AActor>();
	F.Suget->NotifyEncounterStarted(Threat, FVector(500,0,160), true);
	FTerSugetStateTreeTestAccess::ReactionReady(*F.Suget);
	F.Step();
	TestTrue(TEXT("Encounter selects frightened behavior"), F.HasState(TEXT("Frightened")));
	F.Suget->NotifyEncounterEnded();
	FTerSugetStateTreeTestAccess::RecoveryReady(*F.Suget);
	F.Step();
	TestTrue(TEXT("Recovery deadline selects catch-up"), F.HasState(TEXT("CatchUp")));
	F.Suget->SetActorLocation(FTerSugetStateTreeTestAccess::Follow(*F.Suget));
	F.Step();
	TestTrue(TEXT("Nearby catch-up completes and resumes follow"), F.HasState(TEXT("Follow")));
	TestFalse(TEXT("Encounter cleared after recovery"), F.Suget->IsFrightened());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetTreeInterestTest, "Ter.Suget.StateTree.InterestSequence", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetTreeInterestTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	AActor* Treasure = F.World->SpawnActor<ATerPrototypeTreasure>();
	Treasure->SetActorLocation(FVector(500,0,100));
	F.Suget->NoticeInteractable(Treasure, Treasure->GetActorLocation());
	F.Select();
	TestTrue(TEXT("Interest begins with approach"), F.HasState(TEXT("ApproachInterest")));
	F.Suget->SetActorLocation(FTerSugetStateTreeTestAccess::InterestGoal(*F.Suget));
	F.Step();
	TestTrue(TEXT("Arrival starts stationary performance"), F.HasState(TEXT("PerformInterest")));
	FTerSugetStateTreeTestAccess::HitReaction(*F.Suget, true);
	FTerSugetStateTreeTestAccess::StopAnimation(*F.Suget);
	F.Step();
	TestTrue(TEXT("Hit reaction freezes action progress"), F.HasState(TEXT("PerformInterest")));
	FTerSugetStateTreeTestAccess::HitReaction(*F.Suget, false);
	for (int32 Clip = 1; Clip <= 3; ++Clip)
	{
		FTerSugetStateTreeTestAccess::StopAnimation(*F.Suget);
		F.Step();
		TestTrue(TEXT("Completed clip schedules reposition"), F.HasState(TEXT("RepositionInterest")));
		F.Suget->SetActorLocation(FTerSugetStateTreeTestAccess::InterestGoal(*F.Suget));
		F.Step();
		TestTrue(TEXT("Reposition arrival resumes performance"), F.HasState(TEXT("PerformInterest")));
		TestEqual(TEXT("Dance, dance, greeting clip order retained"), FTerSugetStateTreeTestAccess::InterestClip(*F.Suget), Clip % 3);
	}
	Treasure->SetActorLocation(FVector(800,200,100));
	// New interest notifications require the owner to be within 600 cm.
	F.Leader->SetActorLocation(F.Suget->GetActorLocation() - FVector(200,0,0));
	F.Suget->NoticeInteractable(Treasure, Treasure->GetActorLocation());
	F.Select();
	TestTrue(TEXT("A new interest notification restarts approach during performance"), F.HasState(TEXT("ApproachInterest")));
	F.Suget->SetActorLocation(FTerSugetStateTreeTestAccess::InterestGoal(*F.Suget));
	F.Step();
	TestTrue(TEXT("Changed target reaches a new performance"), F.HasState(TEXT("PerformInterest")));
	F.Leader->SetActorLocation(FVector(5000,0,100));
	F.Step();
	FTerSugetStateTreeTestAccess::DistractionReady(*F.Suget);
	F.Select();
	TestTrue(TEXT("Leader leaving triggers startled state after delay"), F.HasState(TEXT("Startled")));
	FTerSugetStateTreeTestAccess::StartledReady(*F.Suget);
	F.Select();
	TestTrue(TEXT("Startled completion transitions to catch-up"), F.HasState(TEXT("CatchUp")));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetTreeArrivalTest, "Ter.Suget.StateTree.FollowArrival", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetTreeArrivalTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	const FVector Goal = FTerSugetStateTreeTestAccess::Follow(*F.Suget);
	F.Suget->SetActorLocation(Goal + FVector(-20,0,0));
	F.Suget->GetCompanionMovement()->Velocity = FVector(100,0,0);
	F.Step(0.1f);
	TestTrue(TEXT("Near arrival transitions to pass phase"), F.HasState(TEXT("PassWaitingPosition")));
	F.Suget->SetActorLocation(Goal + FVector(20,0,0));
	F.Step(3.1f);
	TestTrue(TEXT("Pass timeout transitions to gentle settling"), F.HasState(TEXT("SettleAtWaitingPosition")));
	F.Suget->SetActorLocation(Goal);
	F.Step();
	TestTrue(TEXT("Settling arrival returns to normal follow movement"), F.HasState(TEXT("MoveToWaitingPosition")));
	F.Suget->SetActorLocation(Goal + FVector(-20,0,0));
	F.Suget->GetCompanionMovement()->Velocity = FVector(100,0,0);
	F.Step(0.1f);
	FTerSugetStateTreeTestAccess::ReactToHit(*F.Suget);
	F.Select();
	TestTrue(TEXT("Hit cancels arrival sequence through a StateTree event"), F.HasState(TEXT("MoveToWaitingPosition")));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetTreeInterestSightTest, "Ter.Suget.StateTree.InterestSightAndReturn", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSugetTreeInterestSightTest::RunTest(const FString& Parameters)
{
	FSugetTreeFixture F;
	AActor* Treasure = F.World->SpawnActor<ATerPrototypeTreasure>();
	Treasure->SetActorLocation(F.Suget->GetActorLocation() + FVector(500,0,0));
	const FVector Home = FTerSugetStateTreeTestAccess::Follow(*F.Suget);
	F.Suget->SetActorLocation(Home + FVector(0,100,0));
	TestTrue(TEXT("Nearby first return tick can acquire interest"), FTerSugetStateTreeTestAccess::CanNotice(*F.Suget));
	FTerSugetStateTreeTestAccess::BeginReturn(*F.Suget);
	const FVector Remembered = FTerSugetStateTreeTestAccess::RememberedGoal(*F.Suget);
	const FVector OriginalLeaderLocation = F.Leader->GetActorLocation();
	F.Leader->SetActorLocation(F.Suget->GetActorLocation() + FVector(601,0,0));
	F.Request(TEXT("Suget.CatchUp"), TerCompanionTags::Behavior_CatchUp);
	F.Select();
	TestTrue(TEXT("Far remembered return selects catch-up"), F.HasState(TEXT("CatchUp")));
	F.Leader->SetActorLocation(OriginalLeaderLocation);
	F.Suget->NoticeInteractable(Treasure, Treasure->GetActorLocation());
	F.Select();
	TestTrue(TEXT("Nearby chest interrupts remembered catch-up"), F.HasState(TEXT("Investigate")));
	TestTrue(TEXT("Interest preserves remembered return for resuming"), FTerSugetStateTreeTestAccess::Returning(*F.Suget));
	TestTrue(TEXT("Interest preserves remembered goal"), FTerSugetStateTreeTestAccess::RememberedGoal(*F.Suget).Equals(Remembered));
	F.Leader->SetActorLocation(F.Suget->GetActorLocation() + FVector(600,0,0));
	TestTrue(TEXT("Exactly 600cm permits new interest"), FTerSugetStateTreeTestAccess::CanNotice(*F.Suget));
	F.Leader->SetActorLocation(F.Suget->GetActorLocation() + FVector(601,0,0));
	TestFalse(TEXT("Beyond 600cm blocks new interest"), FTerSugetStateTreeTestAccess::CanNotice(*F.Suget));
	FTerSugetStateTreeTestAccess::CheckInterestSight(*F.Suget);
	F.Select();
	TestTrue(TEXT("Crossing acquisition range retains existing interest despite pending catch-up"), F.HasState(TEXT("Investigate")));
	F.Suget->NoticeInteractable(Treasure, Treasure->GetActorLocation());
	F.Select();
	TestTrue(TEXT("Rejected far notification does not cancel existing interest"), F.HasState(TEXT("Investigate")));
	F.Leader->SetActorLocation(F.Suget->GetActorLocation() + FVector(5000,0,0));
	FTerSugetStateTreeTestAccess::CheckInterestSight(*F.Suget);
	F.Step();
	TestTrue(TEXT("Wide abandonment range first waits for realization"), F.HasState(TEXT("Investigate")));
	FTerSugetStateTreeTestAccess::DistractionReady(*F.Suget);
	F.Select();
	TestTrue(TEXT("Realization uses existing startled sequence"), F.HasState(TEXT("Startled")));
	FTerSugetStateTreeTestAccess::StartledReady(*F.Suget);
	F.Select();
	TestTrue(TEXT("Startled completion restores catch-up"), F.HasState(TEXT("CatchUp")));
	F.Suget->NoticeInteractable(Treasure, Treasure->GetActorLocation());
	F.Select();
	TestFalse(TEXT("New far notification cannot interrupt catch-up"), F.HasState(TEXT("Investigate")));
	F.Leader->SetActorLocation(F.Suget->GetActorLocation() + FVector(599,0,0));
	TestTrue(TEXT("599cm allows interest during return"), FTerSugetStateTreeTestAccess::CanNotice(*F.Suget));
	F.Suget->NoticeInteractable(Treasure, Treasure->GetActorLocation());
	F.Select();
	TestTrue(TEXT("Visible nearby chest begins investigation again"), F.HasState(TEXT("Investigate")));
	AActor* Wall = F.World->SpawnActor<AActor>();
	UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(20,300,300));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Box->RegisterComponent();
	Wall->SetActorLocation((F.Suget->GetActorLocation() + Treasure->GetActorLocation()) * 0.5f);
	FTerSugetStateTreeTestAccess::CheckInterestSight(*F.Suget);
	F.Select();
	TestTrue(TEXT("Wall cancels interest and resumes catch-up"), F.HasState(TEXT("CatchUp")));
	F.Suget->NoticeInteractable(Treasure, Treasure->GetActorLocation());
	F.Select();
	TestFalse(TEXT("Direct notification cannot acquire chest through wall"), F.HasState(TEXT("Investigate")));
	return true;
}
#endif
