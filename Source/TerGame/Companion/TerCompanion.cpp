// Copyright Epic Games, Inc. All Rights Reserved.

#include "Companion/TerCompanion.h"

#include "Companion/TerCompanionInterestSource.h"
#include "Companion/TerCompanionMovementComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"

ATerCompanion::ATerCompanion(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionComponent = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	CollisionComponent->InitSphereRadius(35.0f);
	CollisionComponent->SetCollisionProfileName(UCollisionProfile::Pawn_ProfileName);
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
	AwarenessSphere->SetSphereRadius(AwarenessRadius);

	if (!CompanionLeader.IsValid())
	{
		if (const UWorld* World = GetWorld())
		{
			if (const APlayerController* PlayerController = World->GetFirstPlayerController())
			{
				CompanionLeader = PlayerController->GetPawn();
			}
		}
	}
}

void ATerCompanion::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	EvaluateBehaviorRequests();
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
		!OtherActor->GetClass()->ImplementsInterface(UTerCompanionInterestSource::StaticClass()))
	{
		return;
	}

	FVector InterestLocation = ITerCompanionInterestSource::Execute_GetCompanionInterestLocation(OtherActor, this);
	if (InterestLocation.IsNearlyZero() && !OtherActor->GetActorLocation().IsNearlyZero())
	{
		InterestLocation = OtherActor->GetActorLocation();
	}
	HandleInterestSourceDetected(OtherActor, InterestLocation);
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
