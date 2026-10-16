// Copyright Epic Games, Inc. All Rights Reserved.

#include "Companion/TerCompanion.h"

#include "Companion/TerCompanionInterestComponent.h"
#include "Companion/TerCompanionMovementComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Physics/TerPhysics.h"
#include "UObject/ConstructorHelpers.h"

ATerCompanion::ATerCompanion(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionComponent = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	CollisionComponent->InitSphereRadius(35.0f);
	// A named profile, not a per-channel override: Suget's path queries look the profile up by name.
	CollisionComponent->SetCollisionProfileName(TerCollisionProfile::Companion);
	SetRootComponent(CollisionComponent);

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(CollisionComponent);

	PlaceholderMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlaceholderMesh"));
	PlaceholderMesh->SetupAttachment(VisualRoot);
	PlaceholderMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlaceholderMesh->SetRelativeScale3D(FVector(0.5f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		PlaceholderMesh->SetStaticMesh(CubeMesh.Object);
	}

	AwarenessSphere = CreateDefaultSubobject<USphereComponent>(TEXT("Awareness"));
	AwarenessSphere->SetupAttachment(CollisionComponent);
	AwarenessSphere->SetAbsolute(false, false, true);
	AwarenessSphere->SetRelativeScale3D(FVector::OneVector);
	AwarenessSphere->InitSphereRadius(AwarenessRadius);
	AwarenessSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	AwarenessSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	AwarenessSphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Overlap);
	AwarenessSphere->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	AwarenessSphere->SetGenerateOverlapEvents(true);
	AwarenessSphere->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::HandleAwarenessBeginOverlap);

	CompanionMovement = CreateDefaultSubobject<UTerCompanionMovementComponent>(TEXT("CompanionMovement"));
	CompanionMovement->SetUpdatedComponent(CollisionComponent);
}

void ATerCompanion::BeginPlay()
{
	Super::BeginPlay();
	// Existing Blueprint component overrides must not shrink the configured world-space radius.
	AwarenessSphere->SetAbsolute(false, false, true);
	AwarenessSphere->SetWorldScale3D(FVector::OneVector);
	AwarenessSphere->SetSphereRadius(AwarenessRadius);

	AActor* InitialLeader = CompanionLeader.Get();
	if (!IsValid(InitialLeader))
	{
		AActor* CompanionOwner = GetOwner();
		if (const APlayerController* OwningController = Cast<APlayerController>(CompanionOwner))
		{
			InitialLeader = OwningController->GetPawn();
		}
		else if (APawn* OwningPawn = Cast<APawn>(CompanionOwner))
		{
			InitialLeader = OwningPawn;
		}
		else if (const UWorld* World = GetWorld(); World && World->GetNetMode() == NM_Standalone)
		{
			if (const APlayerController* PlayerController = World->GetFirstPlayerController())
			{
				InitialLeader = PlayerController->GetPawn();
			}
		}
	}
	SetCompanionLeader(InitialLeader);

	// Include sources already overlapping when this companion starts play.
	TArray<AActor*> OverlappingActors;
	AwarenessSphere->GetOverlappingActors(OverlappingActors);
	for (AActor* Actor : OverlappingActors)
	{
		if (IsValid(Actor) && Actor != this &&
			Actor->FindComponentByClass<UTerCompanionInterestComponent>())
		{
			PendingInterestSources.Add(Actor);
		}
	}
}

void ATerCompanion::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	InterestSightCheckElapsed += DeltaSeconds;
	if (InterestSightCheckElapsed >= 0.2f)
	{
		InterestSightCheckElapsed = 0.0f;
		CheckPendingInterestSources();
	}
	if (!UsesBehaviorStateTree())
	{
		EvaluateBehaviorRequests();
	}
	else
	{
		for (auto It = BehaviorRequests.CreateIterator(); It; ++It)
		{
			if (!IsBehaviorRequestValid(It.Value())) It.RemoveCurrent();
		}
	}
}

void ATerCompanion::SetCompanionLeader(AActor* NewLeader)
{
	CompanionLeader = NewLeader;
}

void ATerCompanion::SubmitBehaviorRequest(FTerCompanionBehaviorRequest Request)
{
	if (Request.RequestId.IsNone() || !Request.BehaviorTag.IsValid())
	{
		return;
	}

	Request.SubmittedAtSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	BehaviorRequests.Add(Request.RequestId, Request);

	if (ActiveBehaviorRequest.RequestId == Request.RequestId)
	{
		ActiveBehaviorRequest = Request;
	}
}

void ATerCompanion::RemoveBehaviorRequest(FName RequestId)
{
	BehaviorRequests.Remove(RequestId);
	if (ActiveBehaviorRequest.RequestId == RequestId)
	{
		ChangeActiveBehavior(FTerCompanionBehaviorRequest());
	}
}

float ATerCompanion::ScoreBehaviorRequest(const FTerCompanionBehaviorRequest& Request) const
{
	if (const FTerCompanionBehaviorPolicy* Policy = FindBehaviorPolicy(Request.BehaviorTag))
	{
		return Policy->BasePriority;
	}

	return -BIG_NUMBER;
}

bool ATerCompanion::IsBehaviorRequestValid(const FTerCompanionBehaviorRequest& Request) const
{
	return Request.BehaviorTag.IsValid() && (!Request.TargetActor || IsValid(Request.TargetActor));
}

void ATerCompanion::HandleActiveBehaviorChanged(const FTerCompanionBehaviorRequest& PreviousRequest,
	const FTerCompanionBehaviorRequest& NewRequest)
{
}

void ATerCompanion::HandleInterestSourceDetected(AActor* InterestActor, const FVector& InterestLocation)
{
}

const FTerCompanionBehaviorPolicy* ATerCompanion::FindBehaviorPolicy(const FGameplayTag& BehaviorTag) const
{
	return BehaviorPolicies.FindByPredicate([&BehaviorTag](const FTerCompanionBehaviorPolicy& Policy)
	{
		return Policy.BehaviorTag == BehaviorTag;
	});
}

void ATerCompanion::HandleAwarenessBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!IsValid(OtherActor) || OtherActor == this ||
		!OtherActor->FindComponentByClass<UTerCompanionInterestComponent>())
	{
		return;
	}

	PendingInterestSources.Add(OtherActor);
}

bool ATerCompanion::IsInterestSourceVisible(AActor* Actor) const
{
	if (!IsValid(Actor) || !GetWorld()) return false;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(CompanionInterestSight), false, this);
	if (AActor* Leader = GetCompanionLeader()) QueryParams.AddIgnoredActor(Leader);
	// The interaction point may float above the chest; sight must reach its actual body.
	const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Actor->GetRootComponent());
	const FVector SightTarget = Body ? Body->Bounds.Origin : Actor->GetActorLocation();
	FHitResult Hit;
	const bool bBlocked = GetWorld()->LineTraceSingleByChannel(
		Hit, GetActorLocation(), SightTarget, ECC_Visibility, QueryParams);
	return !bBlocked || Hit.GetActor() == Actor;
}

void ATerCompanion::CheckPendingInterestSources()
{
	// Remove visible sources before dispatching callbacks so each overlap is discovered only once.
	TArray<TWeakObjectPtr<AActor>> VisibleSources;
	for (auto It = PendingInterestSources.CreateIterator(); It; ++It)
	{
		AActor* Actor = It->Get();
		if (!IsValid(Actor) || !AwarenessSphere->IsOverlappingActor(Actor) ||
			!Actor->FindComponentByClass<UTerCompanionInterestComponent>())
		{
			It.RemoveCurrent();
			continue;
		}

		if (CanNoticeInterestSource() && IsInterestSourceVisible(Actor))
		{
			VisibleSources.Add(Actor);
			It.RemoveCurrent();
		}
	}

	for (const TWeakObjectPtr<AActor>& Source : VisibleSources)
	{
		AActor* Actor = Source.Get();
		if (!IsValid(Actor))
		{
			continue;
		}
		const UTerCompanionInterestComponent* InterestComponent = Actor->FindComponentByClass<UTerCompanionInterestComponent>();
		if (!InterestComponent)
		{
			continue;
		}
		HandleInterestSourceDetected(Actor, InterestComponent->GetCompanionInterestLocation());
	}
}

void ATerCompanion::EvaluateBehaviorRequests()
{
	for (auto It = BehaviorRequests.CreateIterator(); It; ++It)
	{
		if (!IsBehaviorRequestValid(It.Value()))
		{
			It.RemoveCurrent();
		}
	}

	const FTerCompanionBehaviorRequest* BestRequest = nullptr;
	float BestScore = -BIG_NUMBER;
	for (const TPair<FName, FTerCompanionBehaviorRequest>& Pair : BehaviorRequests)
	{
		const float Score = ScoreBehaviorRequest(Pair.Value);
		if (Score > BestScore)
		{
			BestScore = Score;
			BestRequest = &Pair.Value;
		}
	}

	if (!BestRequest)
	{
		if (ActiveBehaviorRequest.BehaviorTag.IsValid())
		{
			ChangeActiveBehavior(FTerCompanionBehaviorRequest());
		}
		return;
	}

	if (!ActiveBehaviorRequest.BehaviorTag.IsValid())
	{
		ChangeActiveBehavior(*BestRequest);
		return;
	}

	if (!BehaviorRequests.Contains(ActiveBehaviorRequest.RequestId) || !IsBehaviorRequestValid(ActiveBehaviorRequest))
	{
		ChangeActiveBehavior(*BestRequest);
		return;
	}

	if (BestRequest->RequestId == ActiveBehaviorRequest.RequestId)
	{
		return;
	}

	const FTerCompanionBehaviorPolicy* ActivePolicy = FindBehaviorPolicy(ActiveBehaviorRequest.BehaviorTag);
	const double CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (ActivePolicy)
	{
		if (!ActivePolicy->bInterruptible || CurrentTime - ActiveBehaviorStartedAt < ActivePolicy->MinimumActiveTime)
		{
			return;
		}

		const float ActiveScore = ScoreBehaviorRequest(ActiveBehaviorRequest);
		if (BestScore < ActiveScore + ActivePolicy->SwitchThreshold)
		{
			return;
		}
	}

	ChangeActiveBehavior(*BestRequest);
}

void ATerCompanion::ChangeActiveBehavior(const FTerCompanionBehaviorRequest& NewRequest)
{
	const FTerCompanionBehaviorRequest PreviousRequest = ActiveBehaviorRequest;
	ActiveBehaviorRequest = NewRequest;
	ActiveBehaviorStartedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;

	HandleActiveBehaviorChanged(PreviousRequest, ActiveBehaviorRequest);
	OnBehaviorChanged.Broadcast(PreviousRequest.BehaviorTag, ActiveBehaviorRequest.BehaviorTag);
}
