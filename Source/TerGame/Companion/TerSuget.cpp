// Copyright Epic Games, Inc. All Rights Reserved.

#include "Companion/TerSuget.h"

#include "Character/Suget/TerSugetFaceComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/Component/TerCombatComponent.h"
#include "GameplayEffect.h"

#include "Companion/TerCompanionInterestComponent.h"
#include "Companion/TerCompanionMovementComponent.h"
#include "Companion/TerCompanionPeekCoverComponent.h"
#include "Companion/TerCompanionTags.h"
#include "Companion/StateTree/TerSugetStateTreeComponent.h"
#include "Companion/Scan/TerScanComponent.h"
#include "Companion/Customization/TerSugetPaintComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SceneComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Character.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "UObject/ConstructorHelpers.h"
#include "Player/TerPlayerController.h"
#include "Physics/TerPhysics.h"

namespace TerSugetRequestIds
{
	const FName Follow(TEXT("Suget.Follow"));
	const FName Investigate(TEXT("Suget.Investigate"));
	const FName ReturnToOwner(TEXT("Suget.ReturnToOwner"));
	const FName Frightened(TEXT("Suget.Frightened"));
	const FName Startled(TEXT("Suget.Startled"));
	const FName CatchUp(TEXT("Suget.CatchUp"));
	const FName IdlePlay(TEXT("Suget.IdlePlay"));
}

ATerSuget::ATerSuget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AwarenessRadius = 1800.0f;
	AwarenessSphere->InitSphereRadius(AwarenessRadius);
	CollisionComponent->SetRelativeScale3D(FVector(0.5f));
	CompanionMovement->Acceleration = 800.0f;
	CompanionMovement->ArrivalRadius = 0.0f;
	CompanionMovement->MaxSpeed = 700.0f;

	SugetMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SugetMesh"));
	SugetMesh->SetupAttachment(GetVisualRoot());
	SugetMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SugetMesh->SetGenerateOverlapEvents(false);
	SugetMesh->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	SugetMesh->SetRelativeScale3D(FVector(2.7625f));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> SugetMeshAsset(
		TEXT("/Game/EmoRobot02/Meshes/SKM_EmoRobot02.SKM_EmoRobot02"));
	if (SugetMeshAsset.Succeeded())
	{
		SugetMesh->SetSkeletalMeshAsset(SugetMeshAsset.Object);
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> DecalsAsset(
		TEXT("/Game/EmoRobot02/Textures/T_EmoRobot02_DecalsMask03.T_EmoRobot02_DecalsMask03"));
	if (DecalsAsset.Succeeded())
	{
		Decals = DecalsAsset.Object;
	}
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleAnimation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_Idle.A_EmoRobot02_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Dance0Animation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_Dance0.A_EmoRobot02_Dance0"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Dance1Animation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_Dance1.A_EmoRobot02_Dance1"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> JumpAnimation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_Jump.A_EmoRobot02_Jump"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> RunAnimation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_Run.A_EmoRobot02_Run"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> TalkAnimation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_EmoTalk.A_EmoRobot02_EmoTalk"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> HelloAnimation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_EmoHello.A_EmoRobot02_EmoHello"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> HitRightAsset(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_getHitRight.A_EmoRobot02_getHitRight"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> HitLeftAsset(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_getHitLeft.A_EmoRobot02_getHitLeft"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> HitFrontAsset(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_getHitfront.A_EmoRobot02_getHitfront"));
	HitRightAnimation = HitRightAsset.Object;
	HitLeftAnimation = HitLeftAsset.Object;
	HitFrontAnimation = HitFrontAsset.Object;
	static ConstructorHelpers::FObjectFinder<UAnimSequence> BumpAnimation(
		TEXT("/Game/EmoRobot02/Animations/A_EmoRobot02_JumpForward.A_EmoRobot02_JumpForward"));
	IdleBumpAnimation = BumpAnimation.Object;
	IdleBumpBounceAnimation = JumpAnimation.Object;
	auto AddPresentation = [this](ETerSugetPresentationState State, UAnimSequence* Animation,
		UAnimSequence* AlternateAnimation = nullptr)
	{
		FTerSugetPresentation& Presentation = StatePresentations.Add(State);
		Presentation.Animation = Animation;
		Presentation.AlternateAnimation = AlternateAnimation;
	};
	AddPresentation(ETerSugetPresentationState::Idle, IdleAnimation.Object);
	AddPresentation(ETerSugetPresentationState::ApproachInterest, Dance0Animation.Object);
	AddPresentation(ETerSugetPresentationState::OrbitInterest, Dance0Animation.Object, Dance1Animation.Object);
	StatePresentations.FindChecked(ETerSugetPresentationState::OrbitInterest).ThirdAnimation = HelloAnimation.Object;
	AddPresentation(ETerSugetPresentationState::StartledByLeaderLeaving, JumpAnimation.Object);
	AddPresentation(ETerSugetPresentationState::ReturnFromInterest, RunAnimation.Object);
	AddPresentation(ETerSugetPresentationState::EncounterStart, JumpAnimation.Object);
	AddPresentation(ETerSugetPresentationState::MoveToCover, TalkAnimation.Object);
	AddPresentation(ETerSugetPresentationState::PeekFromCover, nullptr);
	AddPresentation(ETerSugetPresentationState::ReturnFromCombat, Dance0Animation.Object);

	BehaviorStateTree = CreateDefaultSubobject<UTerSugetStateTreeComponent>(TEXT("BehaviorStateTree"));
	PeekCoverFinder = CreateDefaultSubobject<UTerCompanionPeekCoverComponent>(TEXT("PeekCoverFinder"));
	ScanComponent = CreateDefaultSubobject<UTerScanComponent>(TEXT("ScanComponent"));
	PaintComponent = CreateDefaultSubobject<UTerSugetPaintComponent>(TEXT("PaintComponent"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> NoteMaterial(
		TEXT("/Game/Ter/Character/Suget/Effects/M_SugetExcitedNote.M_SugetExcitedNote"));
	ExcitedNoteMaterial = NoteMaterial.Object;

	auto AddBehaviorPolicy = [this](const FGameplayTag& BehaviorTag, float Priority, float MinimumActiveTime)
	{
		FTerCompanionBehaviorPolicy& Policy = BehaviorPolicies.AddDefaulted_GetRef();
		Policy.BehaviorTag = BehaviorTag;
		Policy.BasePriority = Priority;
		Policy.MinimumActiveTime = MinimumActiveTime;
		Policy.SwitchThreshold = 5.0f;
		Policy.bInterruptible = true;
	};
	AddBehaviorPolicy(TerCompanionTags::Behavior_Follow, 10.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_IdlePlay, 25.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_Investigate, 50.0f, 1.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_ReturnToOwner, 60.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_CatchUp, 70.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_Startled, 90.0f, 0.0f);
	AddBehaviorPolicy(TerCompanionTags::Behavior_Frightened, 100.0f, 0.0f);

	IdleDialogueLines = {
		NSLOCTEXT("TerSuget", "IdleLine1", "어... 우리 어디 가는 거였지?"),
		NSLOCTEXT("TerSuget", "IdleLine2", "잠깐만... 너무 빠르잖아."),
		NSLOCTEXT("TerSuget", "IdleLine3", "이 근처엔 아무것도 없겠지...?"),
	};
}

bool ATerSuget::CanScan() const
{
	return GetActiveBehaviorTag() != TerCompanionTags::Behavior_Investigate;
}

void ATerSuget::SetCompanionLeader(AActor* NewLeader)
{
	if (NewLeader != GetCompanionLeader())
	{
		if (bHasPingDestination)
		{
			bHasPingDestination = false;
			PingWaypoints.Reset();
			GetCompanionMovement()->ClearMoveGoal();
			GetCompanionMovement()->StopMovementImmediately();
			BehaviorStateTree->ResumeLogic(TEXT("Ping leader changed"));
		}
		bHasLastSeenLeaderLocation = false;
		bLeaderVisible = false;
		bReturningViaLastSeenLocation = false;
	}
	if (ATerPlayerController* PreviousLeaderController = RegisteredLeaderController.Get())
	{
		PreviousLeaderController->UnregisterActiveSuget(this);
	}
	RegisteredLeaderController.Reset();

	Super::SetCompanionLeader(NewLeader);

	APawn* LeaderPawn = Cast<APawn>(NewLeader);
	ATerPlayerController* NewController = LeaderPawn ? LeaderPawn->GetController<ATerPlayerController>()
		: Cast<ATerPlayerController>(NewLeader);
	if (NewController)
	{
		NewController->RegisterActiveSuget(this);
		RegisteredLeaderController = NewController;
	}
}

void ATerSuget::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyAppearance();
}

void ATerSuget::ApplyAppearance()
{
	UpdateMeshVisibility();
	if (SugetMesh->GetNumMaterials() == 0) return;

	// 몸체 외형만 갱신한다. 바이저 표정은 BP의 TerSugetFaceComponent가 제어한다.
	UMaterialInstanceDynamic* Material = SugetMesh->CreateDynamicMaterialInstance(0);
	if (!Material) return;

	Material->SetVectorParameterValue(TEXT("Emission Color"), GlowColor);
	Material->SetScalarParameterValue(TEXT("Emission Power"), EmissionPower);
	Material->SetVectorParameterValue(TEXT("Body Color"), BodyColor);
	Material->SetVectorParameterValue(TEXT("Decals Color"), DecalsColor);
	Material->SetScalarParameterValue(TEXT("Metallic"), Metallic);
	Material->SetScalarParameterValue(TEXT("RoughnessA"), Roughness);
	Material->SetTextureParameterValue(TEXT("Decals"), Decals);
	Material->SetScalarParameterValue(TEXT("Tiling X"), DecalTiling.X);
	Material->SetScalarParameterValue(TEXT("Tiling Y"), DecalTiling.Y);
	if (HasActorBegunPlay()) PaintComponent->ApplyToMesh(SugetMesh);
}

void ATerSuget::UpdateMeshVisibility()
{
	const bool bHasSkeletalMesh = SugetMesh->GetSkeletalMeshAsset() != nullptr;
	SugetMesh->SetVisibility(bHasSkeletalMesh);
	PlaceholderMesh->SetVisibility(!bHasSkeletalMesh);
}

void ATerSuget::BeginPlay()
{
	Super::BeginPlay();
	ApplyAppearance();
	DefaultVisualRelativeRotation = GetVisualRoot()->GetRelativeRotation();
	DefaultVisualRelativeLocation = GetVisualRoot()->GetRelativeLocation();
	CollisionComponent->SetGenerateOverlapEvents(true);
	CollisionComponent->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandlePlayerBeginOverlap);
	// Only the movement sphere blocks the player; attached visuals must allow passage too.
	TArray<UPrimitiveComponent*> Primitives;
	GetComponents(Primitives);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		if (Primitive != CollisionComponent)
		{
			for (ECollisionChannel Channel : {ECC_Pawn, ECC_GameTraceChannel5})
			{
				if (Primitive->GetCollisionResponseToChannel(Channel) == ECR_Block)
				{
					Primitive->SetCollisionResponseToChannel(Channel, ECR_Overlap);
				}
			}
		}
	}
	UpdatePlayerCollision();

	FTerCompanionBehaviorRequest FollowRequest;
	FollowRequest.RequestId = TerSugetRequestIds::Follow;
	FollowRequest.BehaviorTag = TerCompanionTags::Behavior_Follow;
	SubmitBehaviorRequest(FollowRequest);

	const float DialogueDelay = FMath::FRandRange(IdleDialogueDelayRange.X, IdleDialogueDelayRange.Y);
	NextIdleDialogueAt = GetWorld()->GetTimeSeconds() + DialogueDelay;
	SetPresentationState(ETerSugetPresentationState::Idle);
	BehaviorStateTree->StartBehavior();
}

void ATerSuget::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearExcitedNotes();
	if (ATerPlayerController* LeaderController = RegisteredLeaderController.Get())
	{
		LeaderController->UnregisterActiveSuget(this);
	}
	RegisteredLeaderController.Reset();

	Super::EndPlay(EndPlayReason);
}

void ATerSuget::Tick(float DeltaSeconds)
{
	if (!bHasPingDestination)
	{
		UpdateIdlePlayRequest();
		UpdateInterestSight(DeltaSeconds);
	}
	Super::Tick(DeltaSeconds);
	if (!bHasPingDestination) BehaviorStateTree->SelectBehavior();
	if (HitReactionUntil > 0.0)
	{
		UpdateHitDodge(DeltaSeconds);
	}
	if (GetWorld()->GetTimeSeconds() < HitReactionUntil)
	{
		ClearExcitedNotes();
		GetCompanionMovement()->ResetBlockedMoveTime();
		UpdatePlayerCollision();
		return;
	}
	if (HitReactionUntil > 0.0 && GetWorld()->GetTimeSeconds() >= HitReactionUntil)
	{
		HitReactionUntil = 0.0;
		GetCompanionMovement()->SetComponentTickEnabled(true);
		if (!PreAttackHitExpression.IsNone())
		{
			if (UTerSugetFaceComponent* Face = FindComponentByClass<UTerSugetFaceComponent>())
			{
				Face->SetExpressionByName(PreAttackHitExpression, true, false);
			}
			PreAttackHitExpression = NAME_None;
		}
		bPresentationInitialized = false;
		// A chest-to-chest hop normally keeps its clip, so restore it explicitly after a hit.
		if (PresentationState == ETerSugetPresentationState::OrbitInterest && bMovingBetweenInterestPoints)
		{
			SugetMesh->PlayAnimation(GetInterestAnimation(), true);
		}
	}
	if (bHasPingDestination)
	{
		SetPresentationState(ETerSugetPresentationState::Idle);
		UpdatePingMovement(DeltaSeconds);
		UpdatePlayerCollision();
		return;
	}
	BehaviorStateTree->TickBehavior(DeltaSeconds);
	UpdateFollowStuckRecovery();
	UpdatePlayerCollision();
	UpdateFollowHover(DeltaSeconds);
	UpdateStatePresentation();
	UpdateExcitedNotes(DeltaSeconds);
	UpdateIdleDialogue();
}

bool ATerSuget::MoveToPing(FVector Location, FVector SurfaceNormal, bool bSurfaceDestination)
{
	if (!GetWorld() || !IsValid(GetCompanionLeader()) || Location.ContainsNaN() || SurfaceNormal.ContainsNaN() ||
		(bSurfaceDestination && SurfaceNormal.IsNearlyZero()) || (!bHasPingDestination && BehaviorStateTree->IsPaused())) return false;
	const float Radius = CollisionComponent->GetScaledSphereRadius();
	FVector Goal = bSurfaceDestination
		? Location + SurfaceNormal.GetSafeNormal() * FMath::Max(80.0f, Radius + 10.0f) : Location;
	// Surface pings use the separate 50m aim trace; only air pings are constrained to 30m.
	const FVector LeaderLocation = GetCompanionLeader()->GetActorLocation();
	const FVector Offset = Goal - LeaderLocation;
	if (!bSurfaceDestination && Offset.SizeSquared() > FMath::Square(PingMaximumRange))
	{
		Goal = LeaderLocation + Offset.GetSafeNormal() * PingMaximumRange;
		Location = Goal;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SugetPingDestination), false, this);
	Params.AddIgnoredActor(GetCompanionLeader());
	if (GetWorld()->OverlapBlockingTestByProfile(Goal, FQuat::Identity, CollisionComponent->GetCollisionProfileName(),
		FCollisionShape::MakeSphere(Radius), Params)) return false;
	TArray<FVector> Route;
	if (!BuildPingRoute(Goal, Route)) return false;
	if (!bHasPingDestination)
	{
		BehaviorStateTree->PauseLogic(TEXT("Player ping command"));
		StopIdlePlay();
		ClearExcitedNotes();
		// Remove the old follow hover offset before the command takes over the visual.
		GetVisualRoot()->SetRelativeLocation(DefaultVisualRelativeLocation);
		FollowHoverWeight = 0.0f;
	}
	bHasPingDestination = true;
	PingLocation = Location;
	PingMoveGoal = Goal;
	PingWaypoints = MoveTemp(Route);
	PingWaypointIndex = 0;
	NextPingRouteCheckAt = GetWorld()->GetTimeSeconds() + 0.25;
	GetCompanionMovement()->ResetBlockedMoveTime();
	SetPresentationState(ETerSugetPresentationState::Idle);
	UpdatePingMovement(0.0f);
	return true;
}

void ATerSuget::RecallToLeader()
{
	if (!IsValid(GetCompanionLeader())) return;
	if (bHasPingDestination)
	{
		bHasPingDestination = false;
		PingWaypoints.Reset();
		BehaviorStateTree->ResumeLogic(TEXT("Player recalled Suget"));
	}
	GetCompanionMovement()->ClearMoveGoal();
	GetCompanionMovement()->StopMovementImmediately();
	StopIdlePlay();
	RemoveBehaviorRequest(TerSugetRequestIds::IdlePlay);
	RemoveBehaviorRequest(TerSugetRequestIds::Investigate);
	RemoveBehaviorRequest(TerSugetRequestIds::Startled);
	RemoveBehaviorRequest(TerSugetRequestIds::CatchUp);
	StartledReadyAt = -1.0;
	DistractionReadyAt = -1.0;
	bDistractionTimerActive = false;
	// An explicit recall returns to the character's current follow point.
	bReturningViaLastSeenLocation = false;
	FollowArrivalPhase = EFollowArrivalPhase::None;
	FTerCompanionBehaviorRequest ReturnRequest;
	ReturnRequest.RequestId = TerSugetRequestIds::ReturnToOwner;
	ReturnRequest.BehaviorTag = TerCompanionTags::Behavior_ReturnToOwner;
	ReturnRequest.TargetActor = GetCompanionLeader();
	SubmitBehaviorRequest(ReturnRequest);
	BehaviorStateTree->SelectBehavior();
}

bool ATerSuget::IsPingSegmentClear(const FVector& Start, const FVector& End, FHitResult& Hit) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SugetPingRoute), false, this);
	Params.AddIgnoredActor(GetCompanionLeader());
	return !GetWorld()->SweepSingleByProfile(Hit, Start, End, FQuat::Identity,
		CollisionComponent->GetCollisionProfileName(),
		FCollisionShape::MakeSphere(CollisionComponent->GetScaledSphereRadius()), Params);
}

bool ATerSuget::BuildPingRoute(const FVector& Goal, TArray<FVector>& OutWaypoints) const
{
	OutWaypoints.Reset();
	const FVector Start = GetActorLocation();
	FHitResult DirectHit;
	if (IsPingSegmentClear(Start, Goal, DirectHit))
	{
		OutWaypoints.Add(Goal);
		return true;
	}
	// Expand a visibility graph around blocking components. Every edge uses the flying body's sweep.
	constexpr int32 MaximumNodes = 128;
	constexpr int32 MaximumPasses = 8;
	TArray<FVector> Nodes = {Start, Goal};
	TArray<FVector> BestRoute;
	float BestDistance = BIG_NUMBER;
	TMap<uint64, float> Edges;
	TSet<TWeakObjectPtr<UPrimitiveComponent>> Expanded;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> Blockers;
	Blockers.Add(DirectHit.GetComponent());
	const float Clearance = CollisionComponent->GetScaledSphereRadius() + 15.0f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SugetPingRouteNode), false, this);
	Params.AddIgnoredActor(GetCompanionLeader());
	const auto AddNode = [&](const FVector& Point)
	{
		if (Nodes.Num() >= MaximumNodes) return;
		for (const FVector& Existing : Nodes) if (Existing.Equals(Point, 1.0f)) return;
		if (!GetWorld()->OverlapBlockingTestByProfile(Point, FQuat::Identity,
			CollisionComponent->GetCollisionProfileName(), FCollisionShape::MakeSphere(Clearance), Params))
		{
			Nodes.Add(Point);
		}
	};
	for (int32 Pass = 0; Pass < MaximumPasses; ++Pass)
	{
		const int32 PreviousNodeCount = Nodes.Num();
		for (const TWeakObjectPtr<UPrimitiveComponent>& WeakBlocker : Blockers)
		{
			UPrimitiveComponent* Component = WeakBlocker.Get();
			if (!Component || Expanded.Contains(WeakBlocker)) continue;
			Expanded.Add(WeakBlocker);
			const FVector Center = Component->Bounds.Origin;
			const FVector Extent = Component->Bounds.BoxExtent + FVector(Clearance);
			// Nearby face/edge points allow short overflights without visiting distant box corners.
			for (const FVector& Anchor : {Start, Goal})
			{
				const FVector Near(
					FMath::Clamp(Anchor.X, Center.X - Extent.X, Center.X + Extent.X),
					FMath::Clamp(Anchor.Y, Center.Y - Extent.Y, Center.Y + Extent.Y),
					FMath::Clamp(Anchor.Z, Center.Z - Extent.Z, Center.Z + Extent.Z));
				for (int32 Side : {-1, 1})
				{
					AddNode(FVector(Near.X, Near.Y, Center.Z + Side * Extent.Z));
					AddNode(FVector(Center.X + Side * Extent.X, Near.Y, Near.Z));
					AddNode(FVector(Near.X, Center.Y + Side * Extent.Y, Near.Z));
				}
			}
			for (int32 X : {-1, 1})
			{
				for (int32 Y : {-1, 1})
				{
					for (double Z : {Center.Z - Extent.Z, Center.Z + Extent.Z, Start.Z, Goal.Z})
					{
						AddNode(FVector(Center.X + X * Extent.X, Center.Y + Y * Extent.Y, Z));
					}
				}
			}
			AddNode(Center + FVector(0.0f, 0.0f, Extent.Z));
		}
		Blockers.Reset();
		if (Nodes.Num() == PreviousNodeCount) break;
		TArray<float> Distances;
		TArray<int32> Previous;
		TArray<bool> Visited;
		Distances.Init(BIG_NUMBER, Nodes.Num());
		Previous.Init(INDEX_NONE, Nodes.Num());
		Visited.Init(false, Nodes.Num());
		Distances[0] = 0.0f;
		for (int32 Step = 0; Step < Nodes.Num(); ++Step)
		{
			int32 Nearest = INDEX_NONE;
			for (int32 Index = 0; Index < Nodes.Num(); ++Index)
			{
				if (!Visited[Index] && Distances[Index] < BIG_NUMBER &&
					(Nearest == INDEX_NONE || Distances[Index] < Distances[Nearest])) Nearest = Index;
			}
			if (Nearest == INDEX_NONE) break;
			if (Nearest == 1)
			{
				if (Distances[1] < BestDistance)
				{
					BestDistance = Distances[1];
					BestRoute.Reset();
					for (int32 Index = 1; Index != 0; Index = Previous[Index]) BestRoute.Add(Nodes[Index]);
					for (int32 A = 0, B = BestRoute.Num() - 1; A < B; ++A, --B) BestRoute.Swap(A, B);
				}
				// Expand newly discovered blockers before settling for the first feasible route.
				break;
			}
			Visited[Nearest] = true;
			for (int32 Index = 0; Index < Nodes.Num(); ++Index)
			{
				if (Visited[Index]) continue;
				const uint64 Key = (static_cast<uint64>(FMath::Min(Nearest, Index)) << 32) |
					static_cast<uint64>(FMath::Max(Nearest, Index));
				float* Cost = Edges.Find(Key);
				if (!Cost)
				{
					FHitResult Hit;
					const bool bClear = IsPingSegmentClear(Nodes[Nearest], Nodes[Index], Hit);
					Cost = &Edges.Add(Key, bClear ? static_cast<float>(FVector::Dist(Nodes[Nearest], Nodes[Index])) : BIG_NUMBER);
					if (!bClear && Hit.GetComponent()) Blockers.AddUnique(Hit.GetComponent());
				}
				const float Distance = Distances[Nearest] + *Cost;
				if (Distance < Distances[Index])
				{
					Distances[Index] = Distance;
					Previous[Index] = Nearest;
				}
			}
		}
	}
	OutWaypoints = MoveTemp(BestRoute);
	return !OutWaypoints.IsEmpty();
}

void ATerSuget::UpdatePingMovement(float DeltaSeconds)
{
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	Movement->MaxSpeed = CatchUpSpeed;
	if (PingWaypoints.IsValidIndex(PingWaypointIndex) &&
		Movement->IsAtPreciseLocation(PingWaypoints[PingWaypointIndex])) ++PingWaypointIndex;
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Movement->IsAtPreciseLocation(PingMoveGoal) && Now >= NextPingRouteCheckAt)
	{
		FHitResult Hit;
		// Skip obsolete detours as soon as a later waypoint (including the goal) is reachable.
		for (int32 Index = PingWaypoints.Num() - 1; Index > PingWaypointIndex; --Index)
		{
			if (IsPingSegmentClear(GetActorLocation(), PingWaypoints[Index], Hit))
			{
				PingWaypointIndex = Index;
				break;
			}
		}
		if (!PingWaypoints.IsValidIndex(PingWaypointIndex) ||
			!IsPingSegmentClear(GetActorLocation(), PingWaypoints[PingWaypointIndex], Hit) ||
			Movement->GetBlockedMoveSeconds() >= 0.5f)
		{
			BuildPingRoute(PingMoveGoal, PingWaypoints);
			PingWaypointIndex = 0;
			Movement->ClearMoveGoal();
			Movement->StopMovementImmediately();
		}
		NextPingRouteCheckAt = Now + (PingWaypoints.IsValidIndex(PingWaypointIndex) ? 0.25 : 1.0);
	}
	if (PingWaypoints.IsValidIndex(PingWaypointIndex))
		Movement->SetPreciseMoveGoal(PingWaypoints[PingWaypointIndex], 5.0f);
	else
	{
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
	}
	const FVector Direction = PingWaypoints.IsValidIndex(PingWaypointIndex)
		? PingWaypoints[PingWaypointIndex] - GetActorLocation() : FVector::ZeroVector;
	if (!Direction.IsNearlyZero(1.0f))
	{
		const FRotator Rotation(0.0f, Direction.Rotation().Yaw, 0.0f);
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Rotation, DeltaSeconds, 6.0f));
	}
	if (Movement->IsAtPreciseLocation(PingMoveGoal))
	{
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
	}
	UpdateCoverPresentation(DeltaSeconds, false);
	// Keep the StateTree paused after arrival so neither follow nor interest can reclaim the goal.
}

void ATerSuget::UpdateFollowStuckRecovery()
{
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	const FGameplayTag Behavior = GetActiveBehaviorTag();
	const bool bFollowing = Behavior == TerCompanionTags::Behavior_Follow || Behavior == TerCompanionTags::Behavior_CatchUp ||
		Behavior == TerCompanionTags::Behavior_ReturnToOwner;
	if (!bFollowing || bEncounterActive || FollowArrivalPhase != EFollowArrivalPhase::None ||
		!IsValid(GetCompanionLeader()) || !Movement->IsComponentTickEnabled() ||
		!Movement->HasMoveGoal() || Movement->IsAtMoveGoal() ||
		GetWorld()->GetTimeSeconds() < HitReactionUntil || (ScanComponent && ScanComponent->IsScanActive()))
	{
		Movement->ResetBlockedMoveTime();
		return;
	}
	if (Movement->GetBlockedMoveSeconds() < 2.0f) return;
	// Retry at most once per two seconds if every camera-side candidate is obstructed.
	Movement->ResetBlockedMoveTime();
	if (ATerPlayerController* LeaderController = RegisteredLeaderController.Get())
	{
		FVector CameraLocation;
		FRotator CameraRotation;
		LeaderController->GetPlayerViewPoint(CameraLocation, CameraRotation);
		TeleportBehindCamera(CameraLocation, CameraRotation);
	}
}

bool ATerSuget::TeleportBehindCamera(const FVector& CameraLocation, const FRotator& CameraRotation)
{
	const float Radius = GetCollisionComponent()->GetScaledSphereRadius() + 5.0f;
	const FCollisionShape Shape = FCollisionShape::MakeSphere(Radius);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SugetStuckRecovery), false, this);
	FCollisionResponseContainer Responses = GetCollisionComponent()->GetCollisionResponseToChannels();
	Responses.SetResponse(ECC_Pawn, ECR_Block);
	Responses.SetResponse(TerObjectType::Player, ECR_Block);
	const FCollisionResponseParams ResponseParams(Responses);
	const ECollisionChannel Channel = GetCollisionComponent()->GetCollisionObjectType();
	const FVector Back = -CameraRotation.Vector();
	const FVector Right = FRotationMatrix(CameraRotation).GetUnitAxis(EAxis::Y);
	for (float Distance : {Radius + 100.0f, Radius + 200.0f, Radius + 300.0f})
	{
		for (float Side : {0.0f, -2.0f * Radius, 2.0f * Radius})
		{
			const FVector Candidate = CameraLocation + Back * Distance + Right * Side;
			FHitResult Hit;
			if (GetWorld()->SweepSingleByChannel(Hit, CameraLocation, Candidate, FQuat::Identity,
				Channel, Shape, QueryParams, ResponseParams) ||
				GetWorld()->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, Channel, Shape, QueryParams, ResponseParams))
				continue;
			if (!TeleportTo(Candidate, GetActorRotation(), false, true)) continue;
			GetCompanionMovement()->ClearMoveGoal();
			GetCompanionMovement()->StopMovementImmediately();
			FollowArrivalPhase = EFollowArrivalPhase::None;
			bHasLastSeenLeaderLocation = false;
			BeginLastSeenReturn();
			if (BehaviorStateTree->IsRunning()) BehaviorStateTree->SendStateTreeEvent(TerCompanionTags::Event_FollowInterrupted);
			bPresentationInitialized = false;
			return true;
		}
	}
	return false;
}

void ATerSuget::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
	bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit)
{
	Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);
	const ACharacter* Character = Cast<ACharacter>(Other);
	// Swept character movement (including dodge) notifies the stationary recipient with bSelfMoved=false.
	if (bSelfMoved || !Character || !Character->IsPlayerControlled() ||
		GetWorld()->GetTimeSeconds() < HitReactionUntil)
	{
		return;
	}
	PlayPlayerHitReaction(HitLocation);
}

void ATerSuget::HandlePlayerBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	const ACharacter* Character = Cast<ACharacter>(OtherActor);
	if (!Character || !Character->IsPlayerControlled() || OtherComponent != Character->GetCapsuleComponent() ||
		FVector::DotProduct(Character->GetVelocity(), GetActorLocation() - Character->GetActorLocation()) <= 0.0f)
	{
		return;
	}
	// Overlap results need not contain an impact point; use the entering capsule's side instead.
	PlayPlayerHitReaction(Character->GetActorLocation());
}

bool ATerSuget::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	const FGameplayEffectSpecHandle* Specs[] =
	{
		&Request.DamageSpec, &Request.PoiseDamageSpec, &Request.ArmorDamageSpec, &Request.KnockbackSpec
	};
	for (const FGameplayEffectSpecHandle* Spec : Specs)
	{
		if (!Spec->IsValid())
		{
			continue;
		}
		const FTerGameplayEffectContext* Context = FTerGameplayEffectContext::Extract(Spec->Data->GetContext());
		const FTerCombatHitData* HitData = Context ? Context->GetCombatHitData() : nullptr;
		const APawn* Attacker = Context
			? Cast<APawn>(Context->GetEffectCauser() ? Context->GetEffectCauser() : Context->GetOriginalInstigator())
			: nullptr;
		if (!HitData || !Attacker || !Attacker->IsPlayerControlled())
		{
			return false;
		}
		// AttackDirection points from the attacker to us; reactions classify the incoming side.
		const FVector Direction = -HitData->GetAttackDirection();
		const FVector HitLocation = Direction.IsNearlyZero() ? Attacker->GetActorLocation()
			: CollisionComponent->GetComponentLocation() + Direction;
		PlayPlayerHitReaction(HitLocation, true);
		return true;
	}
	return false;
}

void ATerSuget::PlayPlayerHitReaction(const FVector& HitLocation, bool bAttackHit)
{
	if (!bAttackHit && GetWorld()->GetTimeSeconds() < HitReactionUntil)
	{
		return;
	}

	const FVector ToImpact = HitLocation - CollisionComponent->GetComponentLocation();
	const FVector IncomingSide = ToImpact.GetSafeNormal2D();
	const FVector Right = GetVisualRoot()->GetRightVector().GetSafeNormal2D();
	const float SideAmount = FVector::DotProduct(IncomingSide, Right);
	const float FrontAmount = FVector::DotProduct(IncomingSide, GetVisualRoot()->GetForwardVector().GetSafeNormal2D());
	// Only frontal attacks use the front clip; rear hits select their nearest left/right side.
	const bool bHitFront = bAttackHit && FrontAmount > 0.0f && FrontAmount >= FMath::Abs(SideAmount);
	const bool bHitRight = SideAmount >= 0.0f;
	UAnimSequence* Animation = bHitFront ? HitFrontAnimation.Get()
		: bHitRight ? HitRightAnimation.Get() : HitLeftAnimation.Get();
	if (Animation)
	{
		RemoveBehaviorRequest(TerSugetRequestIds::IdlePlay);
		HitReactionUntil = GetWorld()->GetTimeSeconds() + Animation->GetPlayLength();
		HitDodgeDirection = bHitFront ? -IncomingSide : Right * (bHitRight ? -1.0f : 1.0f);
		HitDodgeElapsed = 0.0f;
		UTerCompanionMovementComponent* Movement = GetCompanionMovement();
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
		Movement->SetComponentTickEnabled(false);
		FollowArrivalPhase = EFollowArrivalPhase::None;
		UpdatePlayerCollision();
		if (BehaviorStateTree->IsRunning()) BehaviorStateTree->SendStateTreeEvent(TerCompanionTags::Event_FollowInterrupted);
		SugetMesh->PlayAnimation(Animation, false);
		if (bAttackHit)
		{
			// Every confirmed attack restarts the reaction, even when it selects the same clip.
			SugetMesh->SetPosition(0.0f, false);
			if (UTerSugetFaceComponent* Face = FindComponentByClass<UTerSugetFaceComponent>())
			{
				if (PreAttackHitExpression.IsNone())
				{
					PreAttackHitExpression = Face->PresetName;
				}
				Face->SetExpressionByName(AttackHitExpression, true, false);
			}
		}
	}
}

void ATerSuget::UpdateIdlePlayRequest()
{
	ATerPlayerController* LeaderController = RegisteredLeaderController.Get();
	AActor* Leader = GetCompanionLeader();
	const FGameplayTag Behavior = GetActiveBehaviorTag();
	const UTerCombatComponent* Combat = Leader ? Leader->FindComponentByClass<UTerCombatComponent>() : nullptr;
	const bool bPerforming = Behavior == TerCompanionTags::Behavior_IdlePlay && IdlePlayAction != ETerSugetIdlePlay::None;
	if (bPerforming && LeaderController && LeaderController->GetPlayerInactivitySeconds() < IdlePlayDelay &&
		IdleBumpStage != EIdleBumpStage::ReturnHome)
	{
		bIdleReturnRequested = true;
	}
	const bool bReturningHome = bPerforming && (IdleBumpStage == EIdleBumpStage::ReturnHome || bIdleReturnRequested);
	const bool bOwnBumpReaction = Behavior == TerCompanionTags::Behavior_IdlePlay &&
		IdlePlayAction == ETerSugetIdlePlay::BodyBump &&
		Combat && Combat->IsHarmlessStaggerActive();
	const bool bCanPlay = LeaderController && LeaderController->IsLocalController() && IsValid(Leader) &&
		(bReturningHome || LeaderController->GetPlayerInactivitySeconds() >= IdlePlayDelay) &&
		GetWorld()->GetTimeSeconds() >= NextIdlePlayAt && !bEncounterActive && !bReturningViaLastSeenLocation &&
		GetWorld()->GetTimeSeconds() >= HitReactionUntil && (!ScanComponent || !ScanComponent->IsScanActive()) &&
		(Behavior == TerCompanionTags::Behavior_Follow || Behavior == TerCompanionTags::Behavior_IdlePlay) &&
		(!Combat || (!Combat->IsDead() && (!Combat->IsReacting() || bOwnBumpReaction))) &&
		(Behavior == TerCompanionTags::Behavior_IdlePlay ||
			FVector::DistSquared(GetActorLocation(), Leader->GetActorLocation()) <= FMath::Square(350.0f));
	if (!bCanPlay)
	{
		RemoveBehaviorRequest(TerSugetRequestIds::IdlePlay);
		return;
	}
	FTerCompanionBehaviorRequest Request;
	Request.RequestId = TerSugetRequestIds::IdlePlay;
	Request.BehaviorTag = TerCompanionTags::Behavior_IdlePlay;
	Request.TargetActor = Leader;
	SubmitBehaviorRequest(Request);
}

void ATerSuget::StopIdlePlay()
{
	bIdleReturnRequested = false;
	if (IdleBumpStage == EIdleBumpStage::GlanceTurn || IdleBumpStage == EIdleBumpStage::GlanceHold)
	{
		if (UTerSugetFaceComponent* Face = FindComponentByClass<UTerSugetFaceComponent>())
			Face->SetGaze(FTerSugetGazeRequest());
	}
	IdlePlayAction = ETerSugetIdlePlay::None;
	NextIdlePlayAt = GetWorld()->GetTimeSeconds() + IdlePlayDelay;
	GetCompanionMovement()->ClearMoveGoal();
	GetCompanionMovement()->StopMovementImmediately();
	bPresentationInitialized = false;
	if (!PreIdlePlayExpression.IsNone())
	{
		if (UTerSugetFaceComponent* Face = FindComponentByClass<UTerSugetFaceComponent>())
		{
			Face->SetExpressionByName(PreIdlePlayExpression, true, false);
		}
		PreIdlePlayExpression = NAME_None;
	}
}

bool ATerSuget::UpdateIdlePlay(float DeltaSeconds)
{
	ACharacter* Leader = Cast<ACharacter>(GetCompanionLeader());
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	if (!Leader)
	{
		RemoveBehaviorRequest(TerSugetRequestIds::IdlePlay);
		return false;
	}
	const FVector Center = Leader->GetActorLocation();
	IdleBumpPauseElapsed += DeltaSeconds;
	if (IdleBumpStage == EIdleBumpStage::GlanceTurn || IdleBumpStage == EIdleBumpStage::GlanceHold)
	{
		if (UTerSugetFaceComponent* Face = FindComponentByClass<UTerSugetFaceComponent>())
		{
			const float TurnTime = IdleBumpStage == EIdleBumpStage::GlanceHold ? 1.0f
				: FMath::Clamp(IdleBumpPauseElapsed, 0.0f, 1.0f);
			const FVector LocalTarget = GetVisualRoot()->GetComponentTransform()
				.InverseTransformVectorNoScale(Center - GetVisualRoot()->GetComponentLocation());
			FTerSugetGazeRequest GazeRequest;
			GazeRequest.Mode = ETerSugetGazeMode::Direct;
			// Screen right on the robot's visor is the body's left.
			GazeRequest.Direction = FVector2D(-FMath::Sign(LocalTarget.Y), 0.0f);
			GazeRequest.Distance = 0.5f * TurnTime * TurnTime * (3.0f - 2.0f * TurnTime);
			Face->SetGaze(GazeRequest);
		}
	}
	Movement->MaxSpeed = 300.0f;
	const FVector FrontLeftDirection = (IdlePlayForward - IdleBumpSide).GetSafeNormal();
	const FVector FrontLeft = Center + FrontLeftDirection * IdlePlayRadius + FVector(0.0f, 0.0f, 25.0f);
	const FVector FrontRight = Center + (IdlePlayForward + IdleBumpSide).GetSafeNormal() * IdlePlayRadius + FVector(0.0f, 0.0f, 25.0f);
	const auto MoveTo = [&](const FVector& Goal)
	{
		Movement->SetPreciseMoveGoal(Goal, 2.0f);
		return Movement->IsAtPreciseLocation(Goal);
	};
	switch (IdleBumpStage)
	{
	case EIdleBumpStage::HomeApproach:
		return MoveTo(GetFollowLocation());
	case EIdleBumpStage::InitialWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::LeftApproach:
		return MoveTo(FrontLeft);
	case EIdleBumpStage::LeftWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::TiltWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::RightApproach:
		return MoveTo(FrontRight);
	case EIdleBumpStage::RightWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::LeftReturn:
		return MoveTo(FrontLeft);
	case EIdleBumpStage::LeftReturnWatch:
	case EIdleBumpStage::AngryWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::DazedWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::Charge:
	{
		Movement->MaxSpeed = 500.0f;
		Movement->SetSoftMoveGoal(Center + FVector(0.0f, 0.0f, 25.0f), 20.0f);
		const float ContactDistance = GetCollisionComponent()->GetScaledSphereRadius() + Leader->GetCapsuleComponent()->GetScaledCapsuleRadius() + 5.0f;
		if (FVector::DistSquared2D(GetActorLocation(), Center) <= FMath::Square(ContactDistance) &&
			FMath::Abs(GetActorLocation().Z - Center.Z) <= Leader->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
		{
			++IdleBumpCount;
			if (UTerCombatComponent* Combat = Leader->FindComponentByClass<UTerCombatComponent>())
				Combat->PlayHarmlessStagger(Center - GetActorLocation(), 0.35f);
			return true;
		}
		break;
	}
	case EIdleBumpStage::Retreat:
		Movement->SetPreciseMoveGoal(FrontLeft, 2.0f);
		if (Movement->IsAtPreciseLocation(FrontLeft))
		{
			Movement->ClearMoveGoal();
			Movement->StopMovementImmediately();
			if (!IdleBumpAnimation || !SugetMesh->IsPlaying())
			{
				return true;
			}
		}
		break;
	case EIdleBumpStage::AfterDoubleWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::Bounce:
		return !IdleBumpBounceAnimation || !SugetMesh->IsPlaying();
	case EIdleBumpStage::Leave:
		return MoveTo(FrontLeft + FrontLeftDirection * 60.0f);
	case EIdleBumpStage::AwayWait:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::GlanceTurn:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::GlanceHold:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::ReturnFront:
		Movement->MaxSpeed = InterestRepositionSpeed;
		return MoveTo(FrontLeft);
	case EIdleBumpStage::FinalAngryWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::FinalDazedWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::SadWatch:
		return IdleBumpPauseElapsed >= 1.0f;
	case EIdleBumpStage::GroundApproach:
		return MoveTo(IdleGroundLocation);
	case EIdleBumpStage::GroundPlay:
	{
		// Keep rubbing the same patch until a non-camera input requests ReturnHome.
		const float Phase = IdleBumpPauseElapsed * 2.0f * PI / 1.6f;
		Movement->MaxSpeed = 40.0f;
		Movement->SetPreciseMoveGoal(IdleGroundLocation + IdleBumpSide * (FMath::Sin(Phase) * 8.0f), 2.0f);
		break;
	}
	case EIdleBumpStage::ReturnHome:
		Movement->MaxSpeed = CatchUpSpeed;
		Movement->SetPreciseMoveGoal(GetReturnLocation(), 2.0f);
		if (!bReturningViaLastSeenLocation && Movement->IsAtLocation(GetFollowLocation(), 12.0f))
		{
			StopIdlePlay();
			RemoveBehaviorRequest(TerSugetRequestIds::IdlePlay);
			SetPresentationState(ETerSugetPresentationState::Idle);
			return true;
		}
		break;
	}
	return false;
}

void ATerSuget::SetIdleBumpStage(EIdleBumpStage NewStage)
{
	const bool bWasGlancing = IdleBumpStage == EIdleBumpStage::GlanceTurn || IdleBumpStage == EIdleBumpStage::GlanceHold;
	if (bWasGlancing && NewStage != EIdleBumpStage::GlanceTurn && NewStage != EIdleBumpStage::GlanceHold)
	{
		if (UTerSugetFaceComponent* Face = FindComponentByClass<UTerSugetFaceComponent>())
			Face->SetGaze(FTerSugetGazeRequest());
	}
	IdleBumpStage = NewStage;
	IdleBumpPauseElapsed = 0.0f;
	GetCompanionMovement()->ClearMoveGoal();
	GetCompanionMovement()->StopMovementImmediately();
	if (NewStage == EIdleBumpStage::Retreat) return;
	FName Expression = IdleBumpRepeatExpression;
	switch (NewStage)
	{
	case EIdleBumpStage::HomeApproach:
	case EIdleBumpStage::InitialWatch:
	case EIdleBumpStage::LeftApproach:
	case EIdleBumpStage::LeftWatch:
	case EIdleBumpStage::ReturnHome:
		Expression = TEXT("Base");
		break;
	case EIdleBumpStage::TiltWatch:
	case EIdleBumpStage::RightApproach:
	case EIdleBumpStage::RightWatch:
	case EIdleBumpStage::LeftReturn:
	case EIdleBumpStage::LeftReturnWatch:
		Expression = TEXT("FlatEyes");
		break;
	case EIdleBumpStage::DazedWatch:
	case EIdleBumpStage::FinalDazedWatch:
		Expression = TEXT("Dazed");
		break;
	case EIdleBumpStage::SadWatch:
	case EIdleBumpStage::GroundApproach:
	case EIdleBumpStage::GroundPlay:
		Expression = TEXT("Sad_Small");
		break;
	case EIdleBumpStage::Charge:
		Expression = IdleBumpCount == 0 ? FName(TEXT("Dazed")) : IdleBumpRepeatExpression;
		break;
	default:
		break;
	}
	if (UTerSugetFaceComponent* Face = FindComponentByClass<UTerSugetFaceComponent>())
		Face->SetExpressionByName(Expression, true, false);
	UAnimSequence* Animation = nullptr;
	const bool bOneShot = NewStage == EIdleBumpStage::Charge || NewStage == EIdleBumpStage::Bounce;
	if (NewStage == EIdleBumpStage::Charge) Animation = IdleBumpAnimation;
	else if (NewStage == EIdleBumpStage::Bounce) Animation = IdleBumpBounceAnimation;
	else if (const FTerSugetPresentation* Idle = StatePresentations.Find(ETerSugetPresentationState::Idle)) Animation = Idle->Animation;
	if (Animation) SugetMesh->PlayAnimation(Animation, !bOneShot);
	if (NewStage == EIdleBumpStage::GroundApproach)
	{
		IdleGroundLocation = GetActorLocation();
		FHitResult GroundHit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SugetIdleGround), false, this);
		QueryParams.AddIgnoredActor(GetCompanionLeader());
		if (GetWorld()->LineTraceSingleByChannel(GroundHit, IdleGroundLocation,
			IdleGroundLocation - FVector(0.0f, 0.0f, 500.0f), ECC_Visibility, QueryParams))
		{
			IdleGroundLocation = GroundHit.ImpactPoint + FVector(0.0f, 0.0f, GetCollisionComponent()->GetScaledSphereRadius() + 2.0f);
		}
	}
}

void ATerSuget::UpdateHitDodge(float DeltaSeconds)
{
	constexpr float DodgeDuration = 0.25f;
	const float PreviousAlpha = FMath::Clamp(HitDodgeElapsed / DodgeDuration, 0.0f, 1.0f);
	HitDodgeElapsed = FMath::Min(HitDodgeElapsed + DeltaSeconds, DodgeDuration);
	const float Alpha = HitDodgeElapsed / DodgeDuration;
	// Ease out independently of frame rate, keeping the direction captured when the player hit us.
	const float Distance = HitDodgeDistance * (FMath::Square(1.0f - PreviousAlpha) - FMath::Square(1.0f - Alpha));
	if (Distance > 0.0f)
	{
		FHitResult Hit;
		GetCompanionMovement()->SafeMoveUpdatedComponent(HitDodgeDirection * Distance,
			CollisionComponent->GetComponentQuat(), true, Hit);
	}
}

void ATerSuget::UpdatePlayerCollision()
{
	const FGameplayTag Behavior = GetActiveBehaviorTag();
	const UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	bool bBlockPlayer = GetWorld()->GetTimeSeconds() >= HitReactionUntil &&
		(Behavior == TerCompanionTags::Behavior_Follow || Behavior == TerCompanionTags::Behavior_CatchUp ||
			Behavior == TerCompanionTags::Behavior_ReturnToOwner) && Movement->HasMoveGoal() && !Movement->IsAtMoveGoal();
	// Do not restore blocking inside the player when the reaction finishes.
	TArray<AActor*> OverlappingCharacters;
	CollisionComponent->GetOverlappingActors(OverlappingCharacters, ACharacter::StaticClass());
	for (AActor* Actor : OverlappingCharacters)
	{
		if (CastChecked<ACharacter>(Actor)->IsPlayerControlled())
		{
			bBlockPlayer = false;
			break;
		}
	}
	const ECollisionResponse Response = bBlockPlayer ? ECR_Block : ECR_Overlap;
	// DefaultEngine.ini defines the custom Player object channel as GameTraceChannel5.
	for (ECollisionChannel Channel : {ECC_Pawn, ECC_GameTraceChannel5})
	{
		if (CollisionComponent->GetCollisionResponseToChannel(Channel) != Response)
		{
			CollisionComponent->SetCollisionResponseToChannel(Channel, Response);
		}
	}
}

float ATerSuget::GetReactionDuration(ETerSugetPresentationState State) const
{
	const FTerSugetPresentation* Presentation = StatePresentations.Find(State);
	return FMath::Max(FMath::Max(0.01f, StartledDuration),
		Presentation && Presentation->Animation ? Presentation->Animation->GetPlayLength() : 0.0f);
}

void ATerSuget::SetPresentationState(ETerSugetPresentationState NewState)
{
	if (bPresentationInitialized && PresentationState == NewState)
	{
		return;
	}
	bPresentationInitialized = true;
	PresentationState = NewState;
	bPlayingAlternateAnimation = false;
	bInterestActionStarted = false;
	if (NewState == ETerSugetPresentationState::OrbitInterest)
	{
		InterestAnimationIndex = 0;
	}
	PlayPresentationAnimation();
	// 상황 변경 시에만 표정을 요청하여 매 Tick 진입 연출이 다시 시작되지 않게 한다.
	const FTerSugetPresentation* Presentation = StatePresentations.Find(NewState);
	if (Presentation && !Presentation->ExpressionName.IsNone())
	{
		if (UTerSugetFaceComponent* Face = FindComponentByClass<UTerSugetFaceComponent>())
		{
			Face->SetExpressionByName(Presentation->ExpressionName);
		}
	}
	OnPresentationStateChanged(NewState);
	if (NewState != ETerSugetPresentationState::OrbitInterest) ClearExcitedNotes();
}

void ATerSuget::UpdateExcitedNotes(float DeltaSeconds)
{
	if (PresentationState != ETerSugetPresentationState::OrbitInterest || !ExcitedNoteMaterial ||
		GetNetMode() == NM_DedicatedServer)
	{
		ClearExcitedNotes();
		return;
	}
	if (ExcitedNotes.IsEmpty())
	{
		for (int32 Index = 0; Index < 5; ++Index)
		{
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(ExcitedNoteMaterial, this);
			Material->SetScalarParameterValue(TEXT("NoteVariant"), Index % 2);
			Material->SetScalarParameterValue(TEXT("NoteOpacity"), 0.0f);
			UMaterialBillboardComponent* Note = NewObject<UMaterialBillboardComponent>(this);
			Note->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Note->SetGenerateOverlapEvents(false);
			Note->SetCastShadow(false);
			// The material-sprite proxy uses BaseSizeX vertically and BaseSizeY horizontally.
			Note->AddElement(Material, nullptr, false, 7.0f, 5.0f, nullptr);
			Note->RegisterComponent();
			ExcitedNotes.Add(Note);
			ExcitedNoteMaterials.Add(Material);
			ExcitedNoteOrigins.Add(GetVisualRoot()->GetComponentLocation());
			ExcitedNoteCycles.Add(INDEX_NONE);
		}
	}
	ExcitedNoteElapsed += DeltaSeconds;
	const FVector Center = GetVisualRoot()->GetComponentLocation();
	const float Scale = GetActorScale3D().GetAbsMax();
	const float NoteInterval = 0.5f;
	const float NoteLifetime = 2.0f;
	const float CycleDuration = ExcitedNotes.Num() * NoteInterval;
	for (int32 Index = 0; Index < ExcitedNotes.Num(); ++Index)
	{
		const float Age = ExcitedNoteElapsed - Index * NoteInterval;
		const int32 Cycle = Age >= 0.0f ? FMath::FloorToInt(Age / CycleDuration) : INDEX_NONE;
		if (Cycle != INDEX_NONE && Cycle != ExcitedNoteCycles[Index])
		{
			// Capture the emission position once; existing notes do not follow the bot.
			ExcitedNoteOrigins[Index] = Center;
			ExcitedNoteCycles[Index] = Cycle;
		}
		const float Phase = Age >= 0.0f ? FMath::Clamp(FMath::Fmod(Age, CycleDuration) / NoteLifetime, 0.0f, 1.0f) : 0.0f;
		const float Angle = Index * 2.399963f + FMath::Sin(Age * 2.0f) * 0.12f;
		// A short outward pop settles into the existing slow upward drift.
		const float Burst = 1.0f - FMath::Exp(-Phase * 12.0f);
		const float Radius = (46.0f + 38.0f * Burst + 8.0f * Phase) * Scale;
		const float BurstHeight = (Index % 3 - 1) * 12.0f * Burst;
		ExcitedNotes[Index]->SetWorldLocation(ExcitedNoteOrigins[Index] + FVector(
			FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, (8.0f + BurstHeight + 48.0f * Phase) * Scale));
		const float Opacity = Age >= 0.0f ?
			FMath::Clamp(Phase / 0.03f, 0.0f, 1.0f) * FMath::Clamp((1.0f - Phase) / 0.25f, 0.0f, 1.0f) : 0.0f;
		ExcitedNoteMaterials[Index]->SetScalarParameterValue(TEXT("NoteOpacity"), Opacity);
		ExcitedNoteMaterials[Index]->SetScalarParameterValue(TEXT("NoteTilt"), FMath::Sin(Age * 3.0f + Index) * 0.15f);
	}
}

void ATerSuget::ClearExcitedNotes()
{
	for (UMaterialBillboardComponent* Note : ExcitedNotes)
	{
		if (IsValid(Note)) Note->DestroyComponent();
	}
	ExcitedNotes.Reset();
	ExcitedNoteMaterials.Reset();
	ExcitedNoteOrigins.Reset();
	ExcitedNoteCycles.Reset();
	ExcitedNoteElapsed = 0.0f;
}

UAnimSequence* ATerSuget::GetInterestAnimation() const
{
	const FTerSugetPresentation* Presentation = StatePresentations.Find(ETerSugetPresentationState::OrbitInterest);
	if (!Presentation)
	{
		return nullptr;
	}
	return InterestAnimationIndex == 2 ? Presentation->ThirdAnimation.Get()
		: InterestAnimationIndex == 1 ? Presentation->AlternateAnimation.Get() : Presentation->Animation.Get();
}

bool ATerSuget::IsGreetingPlayer() const
{
	const UAnimSequence* Animation = GetInterestAnimation();
	return !bEncounterActive && GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate &&
		bOrbitingInterest && bInterestActionStarted &&
		Animation && Animation->GetFName() == FName(TEXT("A_EmoRobot02_EmoHello"));
}

void ATerSuget::PlayPresentationAnimation()
{
	if (GetWorld()->GetTimeSeconds() < HitReactionUntil)
	{
		return;
	}
	const FTerSugetPresentation* Presentation = StatePresentations.Find(PresentationState);
	UAnimSequence* Animation = Presentation
		? (bPlayingAlternateAnimation ? Presentation->AlternateAnimation.Get() : Presentation->Animation.Get())
		: nullptr;
	const bool bInspectingChest = PresentationState == ETerSugetPresentationState::OrbitInterest;
	if (bInspectingChest)
	{
		if (bMovingBetweenInterestPoints)
		{
			return;
		}
		Animation = GetInterestAnimation();
		bInterestActionStarted = true;
	}
	if (!Animation)
	{
		SugetMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		SugetMesh->Stop();
		SugetMesh->SetAnimation(nullptr);
		return;
	}
	const bool bOneShot = PresentationState == ETerSugetPresentationState::StartledByLeaderLeaving ||
		PresentationState == ETerSugetPresentationState::EncounterStart;
	const bool bAlternate = Presentation->Animation && Presentation->AlternateAnimation && !bOneShot;
	SugetMesh->PlayAnimation(Animation, !bOneShot && !bAlternate && !bInspectingChest);
}

void ATerSuget::UpdateStatePresentation()
{
	if (GetWorld()->GetTimeSeconds() < HitReactionUntil || GetActiveBehaviorTag() == TerCompanionTags::Behavior_IdlePlay)
	{
		return;
	}
	const FGameplayTag Behavior = GetActiveBehaviorTag();
	ETerSugetPresentationState NewState = ETerSugetPresentationState::Idle;
	if (bEncounterActive)
	{
		const UTerCompanionMovementComponent* Movement = GetCompanionMovement();
		const bool bAtCover = bUsingPeekCover && CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 &&
			Movement && Movement->IsAtPreciseLocation(HideLocation);
		NewState = GetWorld()->GetTimeSeconds() < EncounterStartReactionUntil
			? ETerSugetPresentationState::EncounterStart
			: bAtCover ? ETerSugetPresentationState::PeekFromCover : ETerSugetPresentationState::MoveToCover;
	}
	else if (Behavior == TerCompanionTags::Behavior_Startled)
	{
		NewState = ETerSugetPresentationState::StartledByLeaderLeaving;
	}
	else if (Behavior == TerCompanionTags::Behavior_Investigate)
	{
		NewState = bOrbitingInterest ? ETerSugetPresentationState::OrbitInterest
			: ETerSugetPresentationState::ApproachInterest;
	}
	else if (bReturningFromCombat)
	{
		NewState = ETerSugetPresentationState::ReturnFromCombat;
	}
	else if (bReturningFromInterest)
	{
		NewState = ETerSugetPresentationState::ReturnFromInterest;
	}
	SetPresentationState(NewState);
	if (PresentationState == ETerSugetPresentationState::OrbitInterest)
	{
		// Arrival starts one stationary performance. Its completion schedules the next move, not another clip here.
		if (!bMovingBetweenInterestPoints && !bInterestActionStarted)
		{
			PlayPresentationAnimation();
		}
		return;
	}
	const FTerSugetPresentation* Presentation = StatePresentations.Find(PresentationState);
	if (Presentation && Presentation->Animation && Presentation->AlternateAnimation &&
		PresentationState != ETerSugetPresentationState::StartledByLeaderLeaving &&
		PresentationState != ETerSugetPresentationState::EncounterStart && !SugetMesh->IsPlaying())
	{
		bPlayingAlternateAnimation = !bPlayingAlternateAnimation;
		PlayPresentationAnimation();
	}
}

void ATerSuget::NoticeInteractable(AActor* Interactable, FVector InterestLocation)
{
	if (!IsValid(Interactable) || !CanNoticeInterestSource() || !IsInterestSourceVisible(Interactable))
	{
		return;
	}

	InterestTarget = Interactable;
	InterestVisibilityElapsed = 0.0f;
	UpdateLeaderSightMemory();
	CachedInterestLocation = InterestLocation;
	const FVector ToSuget = GetActorLocation() - GetCurrentInterestLocation();
	InterestOrbitAngle = ToSuget.Rotation().Yaw;
	CurrentInterestHeight = FMath::FRandRange(FMath::Min(InterestMinimumHeight, InterestHeight), InterestHeight);
	bOrbitingInterest = false;
	bMovingBetweenInterestPoints = false;
	bInterestActionStarted = false;
	InterestAnimationIndex = 0;
	bDistractionTimerActive = false;
	DistractionReadyAt = -1.0;

	FTerCompanionBehaviorRequest InterestRequest;
	InterestRequest.RequestId = TerSugetRequestIds::Investigate;
	InterestRequest.BehaviorTag = TerCompanionTags::Behavior_Investigate;
	InterestRequest.TargetActor = Interactable;
	InterestRequest.TargetLocation = InterestLocation;
	InterestRequest.bUseTargetLocation = true; 
	SubmitBehaviorRequest(InterestRequest);
	if (BehaviorStateTree->IsRunning()) BehaviorStateTree->SendStateTreeEvent(TerCompanionTags::Event_InterestChanged);
}

void ATerSuget::NotifyEncounterStarted(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation)
{
	RegisterThreat(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
}

void ATerSuget::NotifyEncounterEnded()
{
	ActiveThreats.Reset();
	if (!bEncounterActive)
	{
		return;
	}

	EncounterRecoveryReadyAt = EncounterRecoveryDelay > 0.0f
		? GetWorld()->GetTimeSeconds() + EncounterRecoveryDelay : -1.0;
}

void ATerSuget::RegisterThreat(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation)
{
	if (!IsValid(ThreatActor))
	{
		return;
	}

	ActiveThreats.Add(ThreatActor);
	BeginFrightenedResponse(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
}

void ATerSuget::UnregisterThreat(AActor* ThreatActor)
{
	ActiveThreats.Remove(ThreatActor);
	if (ActiveThreats.IsEmpty())
	{
		NotifyEncounterEnded();
		return;
	}

	if (CurrentThreat == ThreatActor)
	{
		AActor* ClosestThreat = nullptr;
		float ClosestDistanceSquared = BIG_NUMBER;
		for (AActor* ActiveThreat : ActiveThreats)
		{
			if (!IsValid(ActiveThreat))
			{
				continue;
			}

			const float DistanceSquared = FVector::DistSquared(GetActorLocation(), ActiveThreat->GetActorLocation());
			if (DistanceSquared < ClosestDistanceSquared)
			{
				ClosestDistanceSquared = DistanceSquared;
				ClosestThreat = ActiveThreat;
			}
		}

		if (ClosestThreat)
		{
			BeginFrightenedResponse(ClosestThreat, FVector::ZeroVector, false);
		}
	}
}

void ATerSuget::BeginFrightenedResponse(AActor* ThreatActor, const FVector& SuggestedHideLocation,
	bool bHasSuggestedHideLocation)
{
	const bool bStartingEncounter = !bEncounterActive;
	bEncounterActive = true;
	CurrentThreat = ThreatActor;
	EncounterRecoveryReadyAt = -1.0;
	if (bStartingEncounter)
	{
		bReturningViaLastSeenLocation = false;
		UpdateLeaderSightMemory();
		bReturningFromInterest = false;
		bReturningFromCombat = false;
		StartledReadyAt = -1.0;
		RemoveBehaviorRequest(TerSugetRequestIds::Startled);
		RemoveBehaviorRequest(TerSugetRequestIds::CatchUp);
		RemoveBehaviorRequest(TerSugetRequestIds::Investigate);
		EncounterStartReactionUntil = GetWorld()->GetTimeSeconds() +
			GetReactionDuration(ETerSugetPresentationState::EncounterStart);
		SetPresentationState(ETerSugetPresentationState::EncounterStart);
		OnStartled.Broadcast();
	}

	if (PendingService != ETerCompanionService::None)
	{
		ServiceReactionReadyAt = -1.0;
		RemoveBehaviorRequest(TerSugetRequestIds::ReturnToOwner);
		OnServiceResponse.Broadcast(PendingService, ETerCompanionServiceResponse::BlockedByCombat);
		PendingService = ETerCompanionService::None;
	}

	if (bStartingEncounter || bHasSuggestedHideLocation)
	{
		SelectFrightenedDestination(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
	}
	else
	{
		// A new monster prompts validation, not an unconditional replacement of the current cover.
		NextCoverReevaluationAt = 0.0;
	}

	FTerCompanionBehaviorRequest FrightenedRequest;
	FrightenedRequest.RequestId = TerSugetRequestIds::Frightened;
	FrightenedRequest.BehaviorTag = TerCompanionTags::Behavior_Frightened;
	FrightenedRequest.TargetLocation = HideLocation;
	FrightenedRequest.bUseTargetLocation = true;
	SubmitBehaviorRequest(FrightenedRequest);
}

ETerCompanionServiceResponse ATerSuget::RequestService(ETerCompanionService Service)
{
	if (Service == ETerCompanionService::None || !IsValid(GetCompanionLeader()))
	{
		return ETerCompanionServiceResponse::Unavailable;
	}

	if (bEncounterActive)
	{
		OnServiceResponse.Broadcast(Service, ETerCompanionServiceResponse::BlockedByCombat);
		return ETerCompanionServiceResponse::BlockedByCombat;
	}

	if (FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <= FMath::Square(ServiceUseDistance))
	{
		OnServiceResponse.Broadcast(Service, ETerCompanionServiceResponse::AvailableNow);
		return ETerCompanionServiceResponse::AvailableNow;
	}

	PendingService = Service;
	ServiceReactionReadyAt = ServiceReactionDelay > 0.0f
		? GetWorld()->GetTimeSeconds() + ServiceReactionDelay : -1.0;

	const ETerCompanionServiceResponse Response =
		GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate
		? ETerCompanionServiceResponse::Delayed
		: ETerCompanionServiceResponse::Returning;
	OnServiceResponse.Broadcast(Service, Response);
	return Response;
}

void ATerSuget::HandleActiveBehaviorChanged(const FTerCompanionBehaviorRequest& PreviousRequest,
	const FTerCompanionBehaviorRequest& NewRequest)
{
	Super::HandleActiveBehaviorChanged(PreviousRequest, NewRequest);
	if (PreviousRequest.BehaviorTag == TerCompanionTags::Behavior_IdlePlay &&
		NewRequest.BehaviorTag != TerCompanionTags::Behavior_IdlePlay)
	{
		StopIdlePlay();
	}
	if (NewRequest.BehaviorTag != TerCompanionTags::Behavior_Follow &&
		NewRequest.BehaviorTag != TerCompanionTags::Behavior_CatchUp)
	{
		FollowArrivalPhase = EFollowArrivalPhase::None;
	}

	if (NewRequest.BehaviorTag != TerCompanionTags::Behavior_Investigate)
	{
		bDistractionTimerActive = false;
		DistractionReadyAt = -1.0;
	}
}

bool ATerSuget::CanNoticeInterestSource() const
{
	return !bHasPingDestination && !bEncounterActive && IsValid(GetCompanionLeader()) &&
		FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <= FMath::Square(600.0f);
}

float ATerSuget::ScoreBehaviorRequest(const FTerCompanionBehaviorRequest& Request) const
{
	// Allow nearby interest to interrupt return, then retain it until the normal distraction/recovery sequence.
	if (Request.BehaviorTag == TerCompanionTags::Behavior_CatchUp &&
		bReturningViaLastSeenLocation &&
		(CanNoticeInterestSource() || GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate))
	{
		if (const FTerCompanionBehaviorPolicy* Policy = FindBehaviorPolicy(TerCompanionTags::Behavior_Follow))
			return Policy->BasePriority;
	}
	return Super::ScoreBehaviorRequest(Request);
}

void ATerSuget::UpdateInterestSight(float DeltaSeconds)
{
	InterestVisibilityElapsed += DeltaSeconds;
	if (InterestVisibilityElapsed < 0.2f) return;
	InterestVisibilityElapsed = 0.0f;
	if (InterestTarget && (!IsValid(GetCompanionLeader()) ||
		!IsInterestSourceVisible(InterestTarget)))
	{
		const bool bWasInvestigating = GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate;
		RemoveBehaviorRequest(TerSugetRequestIds::Investigate);
		InterestTarget = nullptr;
		bOrbitingInterest = false;
		bMovingBetweenInterestPoints = false;
		bInterestActionStarted = false;
		if (bWasInvestigating) GetCompanionMovement()->StopMovementImmediately();
	}
}

void ATerSuget::HandleInterestSourceDetected(AActor* InterestActor, const FVector& InterestLocation)
{
	NoticeInteractable(InterestActor, InterestLocation);
}

void ATerSuget::PrepareCurrentBehavior(float DeltaSeconds)
{
	if (PeekCoverFinder)
	{
		PeekCoverFinder->SetDebugEnabled(bShowCoverDebug);
		PeekCoverFinder->SetPeekLeanAngle(SidePeekLeanAngle);
		PeekCoverFinder->SetArrivalTolerance(CoverArrivalRadius);
	}
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	AActor* Leader = GetCompanionLeader();
	if (!Movement || !IsValid(Leader))
	{
		FollowArrivalPhase = EFollowArrivalPhase::None;
		return;
	}

	const FGameplayTag ActiveBehavior = GetActiveBehaviorTag();
	const float DistanceToFollowLocation = FVector::Dist(GetActorLocation(), GetFollowLocation());
	const bool bFollowing = ActiveBehavior == TerCompanionTags::Behavior_Follow ||
		ActiveBehavior == TerCompanionTags::Behavior_CatchUp ||
		ActiveBehavior == TerCompanionTags::Behavior_ReturnToOwner;
	const bool bIdleReturningHome = ActiveBehavior == TerCompanionTags::Behavior_IdlePlay &&
		IdleBumpStage == EIdleBumpStage::ReturnHome;
	if ((bFollowing || bIdleReturningHome) && DistanceToFollowLocation > ResumeFollowDistance &&
		!bReturningViaLastSeenLocation)
	{
		BeginLastSeenReturn();
	}
	const bool bAtPeekCover = ActiveBehavior == TerCompanionTags::Behavior_Frightened && bUsingPeekCover &&
		CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 && Movement->IsAtPreciseLocation(HideLocation);
	if (bFollowing || ActiveBehavior == TerCompanionTags::Behavior_IdlePlay ||
		ActiveBehavior == TerCompanionTags::Behavior_Investigate || bAtPeekCover || bReturningViaLastSeenLocation)
	{
		LeaderSightCheckElapsed += DeltaSeconds;
		if (LeaderSightCheckElapsed >= 0.05f)
		{
			LeaderSightCheckElapsed = 0.0f;
			UpdateLeaderSightMemory();
		}
	}
	if ((bFollowing || bIdleReturningHome) && bReturningViaLastSeenLocation && bLeaderVisible &&
		DistanceToFollowLocation <= ResumeFollowDistance)
	{
		bReturningViaLastSeenLocation = false;
		FollowArrivalPhase = EFollowArrivalPhase::None;
	}
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bShowCoverDebug && bEncounterActive && PeekCoverFinder)
	{
		DrawDebugSphere(GetWorld(), Leader->GetActorLocation(),
			PeekCoverFinder->SearchRadius, 32, FColor::Blue, false, 0.0f, 0, 2.0f);
	}
#endif
}

void ATerSuget::UpdateFrightenedBehavior(float DeltaSeconds)
{
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	Movement->MaxSpeed = FrightenedSpeed;
	UpdateFrightenedCover();
	if (bUsingPeekCover && ActiveCover.MoveWaypoints.IsValidIndex(CoverWaypointIndex))
	{
		if (CoverWaypointIndex < ActiveCover.MoveWaypoints.Num() - 1 &&
			Movement->IsAtPreciseLocation(ActiveCover.MoveWaypoints[CoverWaypointIndex]))
		{
			++CoverWaypointIndex;
		}
		Movement->SetPreciseMoveGoal(ActiveCover.MoveWaypoints[CoverWaypointIndex], CoverArrivalRadius);
	}
	else
	{
		Movement->SetMoveGoal(HideLocation);
	}
}

void ATerSuget::UpdateServiceBehavior()
{
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	AActor* Leader = GetCompanionLeader();
	const float DistanceToFollowLocation = FVector::Dist(GetActorLocation(), GetFollowLocation());
	Movement->MaxSpeed = CatchUpSpeed;
	Movement->SetMoveGoal(GetReturnLocation());

	if (!bReturningViaLastSeenLocation && DistanceToFollowLocation <= ResumeFollowDistance &&
		FVector::DistSquared(GetActorLocation(), Leader->GetActorLocation()) <= FMath::Square(ServiceUseDistance))
	{
		const ETerCompanionService CompletedService = PendingService;
		PendingService = ETerCompanionService::None;
		bReturningViaLastSeenLocation = false;
		RemoveBehaviorRequest(TerSugetRequestIds::ReturnToOwner);
		if (CompletedService != ETerCompanionService::None)
		{
			OnServiceResponse.Broadcast(CompletedService, ETerCompanionServiceResponse::AvailableNow);
		}
	}
}

bool ATerSuget::UpdateFollowBehavior(float DeltaSeconds)
{
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	AActor* Leader = GetCompanionLeader();
	const FGameplayTag ActiveBehavior = GetActiveBehaviorTag();
	const float DistanceToFollowLocation = FVector::Dist(GetActorLocation(), GetFollowLocation());
	const float DistanceToLeader = FVector::Dist(GetActorLocation(), Leader->GetActorLocation());
	const bool bCatchingUp = ActiveBehavior == TerCompanionTags::Behavior_CatchUp || DistanceToLeader > CatchUpDistance;
	Movement->MaxSpeed = bCatchingUp ? CatchUpSpeed : FollowSpeed;
	const FVector ReturnLocation = GetReturnLocation();
	bool bPhaseComplete = false;
	if (bReturningViaLastSeenLocation)
	{
		Movement->SetSoftMoveGoal(ReturnLocation, FollowBrakingDistance);
	}
	else
	{
		bPhaseComplete = UpdateFollowArrival(DeltaSeconds, ReturnLocation);
	}

	if (!bReturningViaLastSeenLocation && ActiveBehavior == TerCompanionTags::Behavior_CatchUp &&
		DistanceToFollowLocation <= ResumeFollowDistance)
	{
		RemoveBehaviorRequest(TerSugetRequestIds::CatchUp);
		bReturningFromInterest = false;
		bReturningFromCombat = false;
		bReturningViaLastSeenLocation = false;
	}
	return bPhaseComplete;
}

void ATerSuget::UpdateLeaderSightMemory()
{
	AActor* Leader = GetCompanionLeader();
	bLeaderVisible = false;
	if (!IsValid(Leader) || !GetWorld())
	{
		return;
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SugetLeaderSightMemory), false, this);
	QueryParams.AddIgnoredActor(Leader);
	FHitResult Hit;
	bLeaderVisible = !GetWorld()->LineTraceSingleByChannel(
		Hit, GetActorLocation(), Leader->GetActorLocation(), ECC_Visibility, QueryParams);
	if (bLeaderVisible)
	{
		// Remember the waiting position, including the player's facing and configured height offset.
		LastSeenFollowLocation = GetFollowLocation();
		bHasLastSeenLeaderLocation = true;
	}
}

void ATerSuget::BeginLastSeenReturn()
{
	UpdateLeaderSightMemory();
	LeaderSightCheckElapsed = 0.0f;
	bReturningViaLastSeenLocation = true;
}

FVector ATerSuget::GetReturnLocation()
{
	if (bReturningViaLastSeenLocation)
	{
		// Without a sighting, wait instead of pursuing an unseen player's current position.
		return bHasLastSeenLeaderLocation ? LastSeenFollowLocation : GetActorLocation();
	}
	return GetFollowLocation();
}

bool ATerSuget::UpdateInvestigateMovement()
{
	if (!IsValid(InterestTarget))
	{
		RemoveBehaviorRequest(TerSugetRequestIds::Investigate);
		return false;
	}
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	Movement->MaxSpeed = bOrbitingInterest ? InterestRepositionSpeed : InvestigateSpeed;
	const FVector OrbitOffset = FVector(InterestOrbitRadius, 0.0f, CurrentInterestHeight)
		.RotateAngleAxis(InterestOrbitAngle, FVector::UpVector);
	if (bMovingBetweenInterestPoints)
	{
		Movement->SetBurstMoveGoal(GetCurrentInterestLocation() + OrbitOffset);
	}
	else
	{
		Movement->SetMoveGoal(GetCurrentInterestLocation() + OrbitOffset);
	}
	return Movement->IsAtMoveGoal();
}

void ATerSuget::UpdateIdleDialogue()
{
	if (!GetWorld() || GetWorld()->GetTimeSeconds() < NextIdleDialogueAt)
	{
		return;
	}

	if (GetActiveBehaviorTag() == TerCompanionTags::Behavior_Follow && IdleDialogueLines.Num() > 0 &&
		IsValid(GetCompanionLeader()) &&
		FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <= FMath::Square(CatchUpDistance))
	{
		OnIdleDialogueRequested.Broadcast(IdleDialogueLines[FMath::RandRange(0, IdleDialogueLines.Num() - 1)]);
	}

	NextIdleDialogueAt = GetWorld()->GetTimeSeconds() +
		FMath::FRandRange(IdleDialogueDelayRange.X, IdleDialogueDelayRange.Y);
}

void ATerSuget::StartDelayedInterestBreak()
{
	if (bDistractionTimerActive)
	{
		return;
	}

	bDistractionTimerActive = true;
	const float Delay = FMath::FRandRange(DistractionDelayRange.X, DistractionDelayRange.Y);
	DistractionReadyAt = Delay > 0.0f ? GetWorld()->GetTimeSeconds() + Delay : -1.0;
}

void ATerSuget::RealizeLeaderIsGone()
{
	bDistractionTimerActive = false;
	if (bEncounterActive || GetActiveBehaviorTag() != TerCompanionTags::Behavior_Investigate ||
		!IsValid(GetCompanionLeader()) ||
		FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <= FMath::Square(InterestAbandonDistance))
	{
		return;
	}

	RemoveBehaviorRequest(TerSugetRequestIds::Investigate);

	FTerCompanionBehaviorRequest StartledRequest;
	StartledRequest.RequestId = TerSugetRequestIds::Startled;
	StartledRequest.BehaviorTag = TerCompanionTags::Behavior_Startled;
	SubmitBehaviorRequest(StartledRequest);
	SetPresentationState(ETerSugetPresentationState::StartledByLeaderLeaving);
	OnStartled.Broadcast();
	StartledReadyAt = GetWorld()->GetTimeSeconds() + GetReactionDuration(ETerSugetPresentationState::StartledByLeaderLeaving);
}

void ATerSuget::FinishStartledReaction()
{
	RemoveBehaviorRequest(TerSugetRequestIds::Startled);
	if (bEncounterActive)
	{
		return;
	}
	bReturningFromInterest = true;
	BeginLastSeenReturn();

	FTerCompanionBehaviorRequest CatchUpRequest;
	CatchUpRequest.RequestId = TerSugetRequestIds::CatchUp;
	CatchUpRequest.BehaviorTag = TerCompanionTags::Behavior_CatchUp;
	SubmitBehaviorRequest(CatchUpRequest);
}

void ATerSuget::BeginServiceReturn()
{
	if (PendingService == ETerCompanionService::None)
	{
		return;
	}

	if (bEncounterActive)
	{
		OnServiceResponse.Broadcast(PendingService, ETerCompanionServiceResponse::BlockedByCombat);
		PendingService = ETerCompanionService::None;
		return;
	}

	if (GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate)
	{
		BeginLastSeenReturn();
	}
	FTerCompanionBehaviorRequest ReturnRequest;
	ReturnRequest.RequestId = TerSugetRequestIds::ReturnToOwner;
	ReturnRequest.BehaviorTag = TerCompanionTags::Behavior_ReturnToOwner;
	ReturnRequest.TargetActor = GetCompanionLeader();
	SubmitBehaviorRequest(ReturnRequest);
}

void ATerSuget::FinishEncounterRecovery()
{
	if (!ActiveThreats.IsEmpty())
	{
		return;
	}

	bEncounterActive = false;
	CurrentThreat = nullptr;
	bUsingPeekCover = false;
	CoverPeekSide = 0.0f;
	ActiveCover = FTerCompanionPeekCoverResult();
	CoverWaypointIndex = 0;
	CoverInvalidSince = -1.0;
	CoverValidationStatus = TEXT("NO COMBAT");
	RemoveBehaviorRequest(TerSugetRequestIds::Frightened);
	bReturningFromCombat = true;
	bReturningFromInterest = false;
	BeginLastSeenReturn();
	FTerCompanionBehaviorRequest CatchUpRequest;
	CatchUpRequest.RequestId = TerSugetRequestIds::CatchUp;
	CatchUpRequest.BehaviorTag = TerCompanionTags::Behavior_CatchUp;
	SubmitBehaviorRequest(CatchUpRequest);
}

void ATerSuget::SelectFrightenedDestination(AActor* ThreatActor, const FVector& SuggestedHideLocation,
	bool bHasSuggestedHideLocation)
{
	bUsingPeekCover = false;
	CoverPeekSide = 0.0f;
	ActiveCover = FTerCompanionPeekCoverResult();
	CoverWaypointIndex = 0;
	CoverInvalidSince = -1.0;
	NextCoverReevaluationAt = GetWorld() ? GetWorld()->GetTimeSeconds() + FMath::Max(0.05f, CoverReevaluationInterval) : 0.0;

	if (bHasSuggestedHideLocation)
	{
		HideLocation = SuggestedHideLocation;
		CoverValidationStatus = TEXT("EXPLICIT DESTINATION");
		return;
	}

	FTerCompanionPeekCoverResult CoverResult;
	if (PeekCoverFinder)
	{
		PeekCoverFinder->SetDebugEnabled(bShowCoverDebug);
		PeekCoverFinder->SetPeekLeanAngle(SidePeekLeanAngle);
		PeekCoverFinder->SetArrivalTolerance(CoverArrivalRadius);
	}
	if (PeekCoverFinder && PeekCoverFinder->FindBestPeekCover(GetCompanionLeader(), GetActiveThreatActors(), CoverResult))
	{
		ActiveCover = CoverResult;
		HideLocation = CoverResult.HideLocation;
		bUsingPeekCover = true;
		CoverValidationStatus = TEXT("MOVING TO COVER");
		CoverPeekSide = CoverResult.PeekDirection == ETerCompanionPeekDirection::Left ? -1.0f
			: CoverResult.PeekDirection == ETerCompanionPeekDirection::Right ? 1.0f : 0.0f;
		return;
	}

	const FVector ThreatLocation = IsValid(ThreatActor) ? ThreatActor->GetActorLocation() : GetActorLocation();
	FVector AwayDirection = GetActorLocation() - ThreatLocation;
	AwayDirection.Z = 0.0f;
	if (!AwayDirection.Normalize())
	{
		AwayDirection = -GetActorForwardVector();
		AwayDirection.Z = 0.0f;
		AwayDirection.Normalize();
	}

	const float CurrentThreatDistance = FVector::Dist2D(GetActorLocation(), ThreatLocation);
	const float MaximumFleeDistance = FMath::Max(FallbackFleeDistance, MaximumFallbackFleeDistance);
	const float TargetThreatDistance = FMath::Clamp(CurrentThreatDistance, FallbackFleeDistance,
		MaximumFleeDistance);
	HideLocation = ThreatLocation + AwayDirection * TargetThreatDistance;
	HideLocation.Z = GetActorLocation().Z;
	CoverValidationStatus = TEXT("NO COVER -> FLEE");
}

TArray<AActor*> ATerSuget::GetActiveThreatActors() const
{
	TArray<AActor*> Threats;
	for (AActor* Threat : ActiveThreats)
	{
		if (IsValid(Threat))
		{
			Threats.Add(Threat);
		}
	}
	return Threats;
}

void ATerSuget::UpdateFrightenedCover()
{
	if (!PeekCoverFinder || ActiveThreats.IsEmpty())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (bUsingPeekCover && (!IsValid(ActiveCover.CoverActor) || !IsValid(ActiveCover.CoverComponent)))
	{
		SelectFrightenedDestination(CurrentThreat, FVector::ZeroVector, false);
		return;
	}
	if (Now < NextCoverReevaluationAt)
	{
		return;
	}
	NextCoverReevaluationAt = Now + FMath::Max(0.05f, CoverReevaluationInterval);
	if (!bUsingPeekCover)
	{
		SelectFrightenedDestination(CurrentThreat, FVector::ZeroVector, false);
		return;
	}

	const UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	const bool bAtCover = CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 &&
		Movement && Movement->IsAtPreciseLocation(HideLocation);
	bool bValid = PeekCoverFinder->IsCoverValid(ActiveCover, GetCompanionLeader(), GetActiveThreatActors(),
		bAtCover, CoverValidationStatus);
	if (bValid && !bAtCover && ActiveCover.MoveWaypoints.IsValidIndex(CoverWaypointIndex) &&
		!PeekCoverFinder->IsMoveSegmentClear(GetActorLocation(), ActiveCover.MoveWaypoints[CoverWaypointIndex]))
	{
		bValid = false;
		CoverValidationStatus = TEXT("MOVE ROUTE BLOCKED");
	}
	if (bValid)
	{
		CoverInvalidSince = -1.0;
		return;
	}
	if (CoverInvalidSince < 0.0)
	{
		CoverInvalidSince = Now;
	}
	if (Now - CoverInvalidSince >= CoverInvalidGracePeriod)
	{
		SelectFrightenedDestination(CurrentThreat, FVector::ZeroVector, false);
	}
}

void ATerSuget::UpdateCoverPresentation(float DeltaSeconds, bool bShouldPeek)
{
	USceneComponent* CompanionVisualRoot = GetVisualRoot();
	if (!CompanionVisualRoot)
	{
		return;
	}

	FRotator TargetRotation = DefaultVisualRelativeRotation;
	float RotationInterpSpeed = PeekRotationInterpSpeed;
	const UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	const bool bAtCover = bShouldPeek && bUsingPeekCover && CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 &&
		Movement && Movement->IsAtPreciseLocation(HideLocation);
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bShowCoverDebug && bEncounterActive)
	{
		float CollisionRadius = 0.0f;
		float CollisionHalfHeight = 0.0f;
		GetSimpleCollisionCylinder(CollisionRadius, CollisionHalfHeight);
		DrawDebugSphere(GetWorld(), GetActorLocation(), CollisionRadius, 16, FColor::White, false, 0.0f);
		DrawDebugLine(GetWorld(), GetActorLocation(), HideLocation, FColor::Green, false, 0.0f);
		if (GEngine)
		{
			const FString Status = FString::Printf(
				TEXT("[Suget State] %s | %s | cover=%s waypoint=%d/%d atCover=%d | toHide=%.0f grace=%.1f/%.1f"),
				*GetActiveBehaviorTag().ToString(), *CoverValidationStatus, *GetNameSafe(ActiveCover.CoverActor),
				CoverWaypointIndex + 1, ActiveCover.MoveWaypoints.Num(), bAtCover,
				FVector::Dist(GetActorLocation(), HideLocation),
				CoverInvalidSince < 0.0 ? 0.0 : GetWorld()->GetTimeSeconds() - CoverInvalidSince, CoverInvalidGracePeriod);
			GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 0.1f, FColor::Yellow, Status, false);
		}
	}
	else if (GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(reinterpret_cast<uint64>(this));
	}
#endif
	FVector LeaderLookLocation = FVector::ZeroVector;
	if (IsValid(GetCompanionLeader()))
	{
		FRotator EyeRotation;
		GetCompanionLeader()->GetActorEyesViewPoint(LeaderLookLocation, EyeRotation);
	}
	AActor* StartledLookTarget = nullptr;
	if (bEncounterActive && GetWorld()->GetTimeSeconds() < EncounterStartReactionUntil)
	{
		// CurrentThreat can be the last registered monster, so choose the nearest active one for the reaction.
		float ClosestDistanceSquared = BIG_NUMBER;
		for (AActor* Threat : ActiveThreats)
		{
			if (!IsValid(Threat))
			{
				continue;
			}
			const float DistanceSquared = FVector::DistSquared(GetActorLocation(), Threat->GetActorLocation());
			if (DistanceSquared < ClosestDistanceSquared)
			{
				ClosestDistanceSquared = DistanceSquared;
				StartledLookTarget = Threat;
			}
		}
	}
	else if (!bEncounterActive && GetActiveBehaviorTag() == TerCompanionTags::Behavior_Startled)
	{
		StartledLookTarget = GetCompanionLeader();
	}
	if (bHasPingDestination)
	{
		const bool bArrived = Movement && Movement->IsAtPreciseLocation(PingMoveGoal);
		const FVector LookLocation = bArrived && IsValid(GetCompanionLeader()) ? LeaderLookLocation : PingLocation;
		const FRotator LocalLookRotation = GetActorTransform()
			.InverseTransformVectorNoScale(LookLocation - GetActorLocation()).Rotation();
		TargetRotation.Yaw += LocalLookRotation.Yaw;
		TargetRotation.Pitch += LocalLookRotation.Pitch;
	}
	else if (IsValid(StartledLookTarget))
	{
		const FVector LookLocation = StartledLookTarget == GetCompanionLeader()
			? LeaderLookLocation : StartledLookTarget->GetActorLocation();
		const FRotator LocalLookRotation = GetActorTransform()
			.InverseTransformVectorNoScale(LookLocation - GetActorLocation()).Rotation();
		TargetRotation.Yaw += LocalLookRotation.Yaw;
		TargetRotation.Pitch += LocalLookRotation.Pitch;
	}
	else if (bAtCover && IsValid(GetCompanionLeader()))
	{
		const FRotator LocalLookRotation = GetActorTransform()
			.InverseTransformVectorNoScale(LeaderLookLocation - GetActorLocation()).Rotation();
		TargetRotation.Yaw = LocalLookRotation.Yaw;
		TargetRotation.Pitch += LocalLookRotation.Pitch;
		TargetRotation.Roll += CoverPeekSide * SidePeekLeanAngle;
	}
	else if (bShouldPeek && !bAtCover && Movement && Movement->HasMoveGoal() &&
		GetWorld()->GetTimeSeconds() >= EncounterStartReactionUntil)
	{
		// Match the active movement goal, including corners on the way to cover.
		const FVector MoveLookLocation = bUsingPeekCover && ActiveCover.MoveWaypoints.IsValidIndex(CoverWaypointIndex)
			? ActiveCover.MoveWaypoints[CoverWaypointIndex] : HideLocation;
		const FRotator LocalLookRotation = GetActorTransform()
			.InverseTransformVectorNoScale(MoveLookLocation - GetActorLocation()).Rotation();
		TargetRotation.Yaw += LocalLookRotation.Yaw;
		TargetRotation.Pitch += LocalLookRotation.Pitch;
	}
	else if (GetActiveBehaviorTag() == TerCompanionTags::Behavior_IdlePlay && IsValid(GetCompanionLeader()))
	{
		FVector LookLocation = LeaderLookLocation;
		const FVector AwayDirection = (IdlePlayForward - IdleBumpSide).GetSafeNormal();
		if (IdleBumpStage == EIdleBumpStage::Leave || IdleBumpStage == EIdleBumpStage::AwayWait)
			LookLocation = GetActorLocation() + AwayDirection * 200.0f;
		else if (IdleBumpStage == EIdleBumpStage::GlanceTurn || IdleBumpStage == EIdleBumpStage::GlanceHold)
		{
			// Turn partway over one second, then hold the same sidelong glare.
			const float TurnTime = IdleBumpStage == EIdleBumpStage::GlanceHold ? 1.0f
				: FMath::Clamp(IdleBumpPauseElapsed, 0.0f, 1.0f);
			const float TurnAlpha = TurnTime * TurnTime * (3.0f - 2.0f * TurnTime);
			LookLocation = GetActorLocation() + FRotator(0.0f, 110.0f * TurnAlpha, 0.0f).RotateVector(AwayDirection) * 200.0f;
			TargetRotation.Roll -= 20.0f * TurnAlpha;
		}
		else if (IdleBumpStage == EIdleBumpStage::GroundApproach || IdleBumpStage == EIdleBumpStage::GroundPlay)
		{
			LookLocation = GetActorLocation() + IdlePlayForward * 100.0f - FVector(0.0f, 0.0f, 60.0f);
			if (IdleBumpStage == EIdleBumpStage::GroundPlay)
				TargetRotation.Roll += FMath::Sin(IdleBumpPauseElapsed * 2.0f * PI / 1.6f) * 10.0f;
		}
		if (IdleBumpStage == EIdleBumpStage::TiltWatch) TargetRotation.Roll += 30.0f;
		RotationInterpSpeed = 5.0f;
		const FRotator LocalLookRotation = GetActorTransform()
			.InverseTransformVectorNoScale(LookLocation - GetActorLocation()).Rotation();
		TargetRotation.Yaw += LocalLookRotation.Yaw;
		TargetRotation.Pitch += LocalLookRotation.Pitch;
	}
	else if (!bShouldPeek && GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate && IsValid(InterestTarget))
	{
		const FVector LookLocation = IsGreetingPlayer() && IsValid(GetCompanionLeader())
			? LeaderLookLocation : GetCurrentInterestLocation();
		const FRotator LocalLookRotation = GetActorTransform()
			.InverseTransformVectorNoScale(LookLocation - GetActorLocation()).Rotation();
		TargetRotation.Yaw += LocalLookRotation.Yaw;
		TargetRotation.Pitch += LocalLookRotation.Pitch;
	}
	else if (!bShouldPeek && IsValid(GetCompanionLeader()))
	{
		const FGameplayTag Behavior = GetActiveBehaviorTag();
		if (Behavior == TerCompanionTags::Behavior_Follow || Behavior == TerCompanionTags::Behavior_CatchUp ||
			Behavior == TerCompanionTags::Behavior_ReturnToOwner)
		{
			// Nearby following should share the player's heading, not look at them on every small correction.
			const bool bNearPlayer = FVector::DistSquared2D(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) <=
				FMath::Square(ShareLeaderFacingDistance);
			if (bNearPlayer)
			{
				RotationInterpSpeed = FollowFacingInterpSpeed;
				TargetRotation.Yaw += FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, GetLeaderFacingRotation().Yaw);
			}
			else
			{
				const FRotator LocalLookRotation = GetActorTransform()
					.InverseTransformVectorNoScale(LeaderLookLocation - GetActorLocation()).Rotation();
				TargetRotation.Yaw += LocalLookRotation.Yaw;
				TargetRotation.Pitch += LocalLookRotation.Pitch;
			}
		}
	}

	const bool bTimedIdleRotation = !bHasPingDestination && GetActiveBehaviorTag() == TerCompanionTags::Behavior_IdlePlay &&
		(IdleBumpStage == EIdleBumpStage::GlanceTurn || IdleBumpStage == EIdleBumpStage::GlanceHold ||
			IdleBumpStage == EIdleBumpStage::ReturnFront);
	const FQuat SmoothedRotation = bTimedIdleRotation ? TargetRotation.Quaternion()
		: FMath::QInterpTo(CompanionVisualRoot->GetRelativeRotation().Quaternion(),
			TargetRotation.Quaternion(), DeltaSeconds, RotationInterpSpeed);
	CompanionVisualRoot->SetRelativeRotation(SmoothedRotation);
}

FRotator ATerSuget::GetLeaderFacingRotation() const
{
	const AActor* Leader = GetCompanionLeader();
	if (!IsValid(Leader))
	{
		return FRotator::ZeroRotator;
	}

	if (const ACharacter* Character = Cast<ACharacter>(Leader))
	{
		const USkeletalMeshComponent* Mesh = Character->GetMesh();
		if (Mesh && Mesh->GetSkinnedAsset() && Mesh->GetNumBones() > 0)
		{
			// GASP can rotate the capsule toward the controller while retaining a different animated heading.
			// Remove the root's reference-pose orientation and the mesh's model-axis correction.
			const FQuat ReferenceRoot = Mesh->GetSkinnedAsset()->GetRefSkeleton().GetRefBonePose()[0].GetRotation();
			const FQuat FacingRotation = Mesh->GetSocketQuaternion(Mesh->GetBoneName(0)) *
				ReferenceRoot.Inverse() * Mesh->GetRelativeRotation().Quaternion().Inverse();
			const FVector Forward = FacingRotation.RotateVector(FVector::ForwardVector).GetSafeNormal2D();
			if (!Forward.IsNearlyZero())
			{
				return FRotator(0.0f, Forward.Rotation().Yaw, 0.0f);
			}
		}
	}
	return FRotator(0.0f, Leader->GetActorRotation().Yaw, 0.0f);
}

FVector ATerSuget::GetFollowLocation() const
{
	const AActor* Leader = GetCompanionLeader();
	return IsValid(Leader) ? Leader->GetActorLocation() + GetLeaderFacingRotation().RotateVector(FollowOffset)
		: GetActorLocation();
}

bool ATerSuget::IsInsideFollowHoldArea() const
{
	const AActor* Leader = GetCompanionLeader();
	if (!IsValid(Leader))
	{
		return false;
	}

	const FVector LocalPosition = GetLeaderFacingRotation().UnrotateVector(GetActorLocation() - Leader->GetActorLocation());
	const FVector AreaOffset = LocalPosition - FVector(FollowOffset.X, 0.0f, FollowOffset.Z);
	return LocalPosition.X < 0.0f &&
		FMath::Abs(AreaOffset.X) <= FMath::Max(0.0f, FollowHoldHalfExtent.X) &&
		FMath::Abs(AreaOffset.Y) <= FMath::Max(0.0f, FollowHoldHalfExtent.Y) &&
		FMath::Abs(AreaOffset.Z) <= FMath::Max(0.0f, FollowHoldHalfExtent.Z);
}

bool ATerSuget::UpdateFollowArrival(float DeltaSeconds, const FVector& FollowLocation)
{
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	const FVector ToGoal = FollowLocation - GetActorLocation();
	if (FollowArrivalPhase == EFollowArrivalPhase::None)
	{
		// Keep the original waiting area, but never cut off a moving arrival at its boundary.
		if (IsInsideFollowHoldArea() && Movement->Velocity.SizeSquared() <= FMath::Square(5.0f))
		{
			Movement->ClearMoveGoal();
			Movement->StopMovementImmediately();
			return false;
		}
		if (ToGoal.SizeSquared() <= FMath::Square(FollowBrakingDistance) &&
			Movement->Velocity.SizeSquared() > FMath::Square(5.0f) &&
			FVector::DotProduct(Movement->Velocity, ToGoal) > 0.0f)
		{
			return true;
		}
		else
		{
			Movement->SetSoftMoveGoal(FollowLocation, FollowBrakingDistance);
			return false;
		}
	}

	if (FollowArrivalPhase == EFollowArrivalPhase::Passing)
	{
		FollowArrivalElapsed += DeltaSeconds;
		// Do not keep pushing into a wall if collision prevents reaching the overshoot point.
		if (Movement->IsAtLocation(FollowOvershootGoal, 2.0f) || FollowArrivalElapsed >= 3.0f)
		{
			return true;
		}
		else
		{
			Movement->SetSoftMoveGoal(FollowOvershootGoal, FollowBrakingDistance);
			return false;
		}
	}

	Movement->MaxSpeed = FMath::Min(Movement->MaxSpeed, 60.0f);
	Movement->SetSoftMoveGoal(FollowLocation, 60.0f, 60.0f);
	if (Movement->IsAtLocation(FollowLocation, 1.0f))
	{
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
		return true;
	}
	return false;
}

void ATerSuget::UpdateFollowHover(float DeltaSeconds)
{
	const FGameplayTag Behavior = GetActiveBehaviorTag();
	const bool bFollowing = Behavior == TerCompanionTags::Behavior_Follow ||
		Behavior == TerCompanionTags::Behavior_CatchUp || Behavior == TerCompanionTags::Behavior_ReturnToOwner;
	// Keep interest performances and precise cover positioning unchanged.
	FollowHoverWeight = bFollowing ? FMath::FInterpTo(FollowHoverWeight, 1.0f, DeltaSeconds, 8.0f) : 0.0f;
	const float Phase = GetWorld()->GetTimeSeconds() * (2.0f * PI / 3.2f);
	const FVector Offset = FollowHoverAmplitude * FVector(
		FMath::Sin(Phase * 0.73f), FMath::Sin(Phase * 1.13f), FMath::Sin(Phase));
	const FVector WorldOffset = GetLeaderFacingRotation().RotateVector(Offset) * FollowHoverWeight;
	// Compensate actor scale so the configured amplitude is always measured in centimetres.
	GetVisualRoot()->SetRelativeLocation(DefaultVisualRelativeLocation + GetActorTransform().InverseTransformVector(WorldOffset));
}

FVector ATerSuget::GetCurrentInterestLocation() const
{
	if (IsValid(InterestTarget))
	{
		if (const UTerCompanionInterestComponent* InterestComponent =
			InterestTarget->FindComponentByClass<UTerCompanionInterestComponent>())
		{
			return InterestComponent->GetCompanionInterestLocation();
		}
	}

	return IsValid(InterestTarget) ? InterestTarget->GetActorLocation() : CachedInterestLocation;
}
