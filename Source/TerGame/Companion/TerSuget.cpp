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
#include "Companion/Scan/TerScanComponent.h"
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
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Player/TerPlayerController.h"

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

	PeekCoverFinder = CreateDefaultSubobject<UTerCompanionPeekCoverComponent>(TEXT("PeekCoverFinder"));
	ScanComponent = CreateDefaultSubobject<UTerScanComponent>(TEXT("ScanComponent"));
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
	UpdateIdlePlayRequest();
	Super::Tick(DeltaSeconds);
	if (HitReactionUntil > 0.0)
	{
		UpdateHitDodge(DeltaSeconds);
	}
	if (GetWorld()->GetTimeSeconds() < HitReactionUntil)
	{
		ClearExcitedNotes();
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
	UpdateCurrentBehavior(DeltaSeconds);
	UpdatePlayerCollision();
	UpdateFollowHover(DeltaSeconds);
	UpdateStatePresentation();
	UpdateExcitedNotes(DeltaSeconds);
	UpdateIdleDialogue();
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
		SetIdleBumpStage(EIdleBumpStage::ReturnHome);
	}
	const bool bReturningHome = bPerforming && IdleBumpStage == EIdleBumpStage::ReturnHome;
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

void ATerSuget::UpdateIdlePlay(float DeltaSeconds)
{
	ACharacter* Leader = Cast<ACharacter>(GetCompanionLeader());
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	if (!Leader)
	{
		RemoveBehaviorRequest(TerSugetRequestIds::IdlePlay);
		return;
	}
	const FVector Center = Leader->GetActorLocation();
	if (IdlePlayAction == ETerSugetIdlePlay::None)
	{
		IdlePlayAction = ETerSugetIdlePlay::BodyBump;
		IdleBumpCount = 0;
		const FRotator LeaderFacing = GetLeaderFacingRotation();
		IdlePlayForward = LeaderFacing.Vector();
		IdleBumpSide = LeaderFacing.RotateVector(FVector::RightVector);
		if (UTerSugetFaceComponent* Face = FindComponentByClass<UTerSugetFaceComponent>())
			PreIdlePlayExpression = Face->PresetName;
		SetIdleBumpStage(EIdleBumpStage::HomeApproach);
	}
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
	const auto MoveTo = [&](const FVector& Goal, EIdleBumpStage NextStage)
	{
		Movement->SetPreciseMoveGoal(Goal, 2.0f);
		if (Movement->IsAtPreciseLocation(Goal)) SetIdleBumpStage(NextStage);
	};
	const auto WaitThen = [&](EIdleBumpStage NextStage)
	{
		if (IdleBumpPauseElapsed >= 1.0f) SetIdleBumpStage(NextStage);
	};
	switch (IdleBumpStage)
	{
	case EIdleBumpStage::HomeApproach:
		MoveTo(GetFollowLocation(), EIdleBumpStage::InitialWatch);
		break;
	case EIdleBumpStage::InitialWatch:
		WaitThen(EIdleBumpStage::LeftApproach);
		break;
	case EIdleBumpStage::LeftApproach:
		MoveTo(FrontLeft, EIdleBumpStage::LeftWatch);
		break;
	case EIdleBumpStage::LeftWatch:
		WaitThen(EIdleBumpStage::TiltWatch);
		break;
	case EIdleBumpStage::TiltWatch:
		WaitThen(EIdleBumpStage::RightApproach);
		break;
	case EIdleBumpStage::RightApproach:
		MoveTo(FrontRight, EIdleBumpStage::RightWatch);
		break;
	case EIdleBumpStage::RightWatch:
		WaitThen(EIdleBumpStage::LeftReturn);
		break;
	case EIdleBumpStage::LeftReturn:
		MoveTo(FrontLeft, EIdleBumpStage::LeftReturnWatch);
		break;
	case EIdleBumpStage::LeftReturnWatch:
	case EIdleBumpStage::AngryWatch:
		WaitThen(EIdleBumpStage::Charge);
		break;
	case EIdleBumpStage::DazedWatch:
		WaitThen(EIdleBumpStage::AngryWatch);
		break;
	case EIdleBumpStage::Charge:
	{
		Movement->MaxSpeed = 500.0f;
		Movement->SetSoftMoveGoal(Center + FVector(0.0f, 0.0f, 25.0f), 20.0f);
		const float ContactDistance = GetCollisionComponent()->GetScaledSphereRadius() + Leader->GetCapsuleComponent()->GetScaledCapsuleRadius() + 5.0f;
		if (FVector::DistSquared2D(GetActorLocation(), Center) <= FMath::Square(ContactDistance) &&
			FMath::Abs(GetActorLocation().Z - Center.Z) <= Leader->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())
		{
			++IdleBumpCount;
			SetIdleBumpStage(EIdleBumpStage::Retreat);
			if (UTerCombatComponent* Combat = Leader->FindComponentByClass<UTerCombatComponent>())
				Combat->PlayHarmlessStagger(Center - GetActorLocation(), 0.35f);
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
				SetIdleBumpStage(IdleBumpCount == 1 ? EIdleBumpStage::DazedWatch
					: IdleBumpCount == 2 ? EIdleBumpStage::Charge
					: IdleBumpCount == 3 ? EIdleBumpStage::AfterDoubleWatch : EIdleBumpStage::FinalAngryWatch);
			}
		}
		break;
	case EIdleBumpStage::AfterDoubleWatch:
		WaitThen(EIdleBumpStage::Bounce);
		break;
	case EIdleBumpStage::Bounce:
		if (!IdleBumpBounceAnimation || !SugetMesh->IsPlaying()) SetIdleBumpStage(EIdleBumpStage::Leave);
		break;
	case EIdleBumpStage::Leave:
		MoveTo(FrontLeft + FrontLeftDirection * 60.0f, EIdleBumpStage::AwayWait);
		break;
	case EIdleBumpStage::AwayWait:
		WaitThen(EIdleBumpStage::GlanceTurn);
		break;
	case EIdleBumpStage::GlanceTurn:
		WaitThen(EIdleBumpStage::GlanceHold);
		break;
	case EIdleBumpStage::GlanceHold:
		WaitThen(EIdleBumpStage::ReturnFront);
		break;
	case EIdleBumpStage::ReturnFront:
		Movement->MaxSpeed = InterestRepositionSpeed;
		MoveTo(FrontLeft, EIdleBumpStage::Charge);
		break;
	case EIdleBumpStage::FinalAngryWatch:
		WaitThen(EIdleBumpStage::FinalDazedWatch);
		break;
	case EIdleBumpStage::FinalDazedWatch:
		WaitThen(EIdleBumpStage::SadWatch);
		break;
	case EIdleBumpStage::SadWatch:
		WaitThen(EIdleBumpStage::GroundApproach);
		break;
	case EIdleBumpStage::GroundApproach:
		MoveTo(IdleGroundLocation, EIdleBumpStage::GroundPlay);
		break;
	case EIdleBumpStage::GroundPlay:
	{
		// Keep rubbing the same patch until a non-camera input requests ReturnHome.
		const float Phase = IdleBumpPauseElapsed * 2.0f * PI / 1.6f;
		Movement->MaxSpeed = 40.0f;
		Movement->SetPreciseMoveGoal(IdleGroundLocation + IdleBumpSide * (FMath::Sin(Phase) * 8.0f), 2.0f);
		break;
	}
	case EIdleBumpStage::ReturnHome:
		Movement->SetPreciseMoveGoal(GetFollowLocation(), 2.0f);
		if (Movement->IsAtLocation(GetFollowLocation(), 12.0f))
		{
			StopIdlePlay();
			RemoveBehaviorRequest(TerSugetRequestIds::IdlePlay);
			SetPresentationState(ETerSugetPresentationState::Idle);
		}
		break;
	}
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
	for (int32 Index = 0; Index < ExcitedNotes.Num(); ++Index)
	{
		const float Age = ExcitedNoteElapsed - Index * 0.32f;
		const int32 Cycle = Age >= 0.0f ? FMath::FloorToInt(Age / 2.0f) : INDEX_NONE;
		if (Cycle != INDEX_NONE && Cycle != ExcitedNoteCycles[Index])
		{
			// Capture the emission position once; existing notes do not follow the bot.
			ExcitedNoteOrigins[Index] = Center;
			ExcitedNoteCycles[Index] = Cycle;
		}
		const float Phase = Age >= 0.0f ? FMath::Fmod(Age, 2.0f) / 2.0f : 0.0f;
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
	if (!IsValid(Interactable) || bEncounterActive)
	{
		return;
	}

	InterestTarget = Interactable;
	bReturningViaLastSeenLocation = false;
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
	GetWorldTimerManager().ClearTimer(DistractionTimerHandle);

	FTerCompanionBehaviorRequest InterestRequest;
	InterestRequest.RequestId = TerSugetRequestIds::Investigate;
	InterestRequest.BehaviorTag = TerCompanionTags::Behavior_Investigate;
	InterestRequest.TargetActor = Interactable;
	InterestRequest.TargetLocation = InterestLocation;
	InterestRequest.bUseTargetLocation = true; 
	SubmitBehaviorRequest(InterestRequest);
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

	GetWorldTimerManager().SetTimer(EncounterRecoveryTimerHandle, this, &ThisClass::FinishEncounterRecovery,
		EncounterRecoveryDelay, false);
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
	GetWorldTimerManager().ClearTimer(EncounterRecoveryTimerHandle);
	if (bStartingEncounter)
	{
		bReturningViaLastSeenLocation = false;
		UpdateLeaderSightMemory();
		bReturningFromInterest = false;
		bReturningFromCombat = false;
		GetWorldTimerManager().ClearTimer(StartledTimerHandle);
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
		GetWorldTimerManager().ClearTimer(ServiceReactionTimerHandle);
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
	GetWorldTimerManager().SetTimer(ServiceReactionTimerHandle, this, &ThisClass::BeginServiceReturn,
		ServiceReactionDelay, false);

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
		GetWorldTimerManager().ClearTimer(DistractionTimerHandle);
	}
}

void ATerSuget::HandleInterestSourceDetected(AActor* InterestActor, const FVector& InterestLocation)
{
	NoticeInteractable(InterestActor, InterestLocation);
}

void ATerSuget::UpdateCurrentBehavior(float DeltaSeconds)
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
	if (ActiveBehavior == TerCompanionTags::Behavior_IdlePlay)
	{
		UpdateIdlePlay(DeltaSeconds);
		UpdateCoverPresentation(DeltaSeconds, false);
		return;
	}
	const bool bAtPeekCover = ActiveBehavior == TerCompanionTags::Behavior_Frightened && bUsingPeekCover &&
		CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 && Movement->IsAtPreciseLocation(HideLocation);
	if (ActiveBehavior == TerCompanionTags::Behavior_Investigate || bAtPeekCover || bReturningViaLastSeenLocation)
	{
		LeaderSightCheckElapsed += DeltaSeconds;
		if (LeaderSightCheckElapsed >= 0.2f)
		{
			LeaderSightCheckElapsed = 0.0f;
			UpdateLeaderSightMemory();
		}
	}
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bShowCoverDebug && bEncounterActive && PeekCoverFinder)
	{
		DrawDebugSphere(GetWorld(), Leader->GetActorLocation(),
			PeekCoverFinder->SearchRadius, 32, FColor::Blue, false, 0.0f, 0, 2.0f);
	}
#endif
	if (ActiveBehavior == TerCompanionTags::Behavior_Frightened)
	{
		if (GetWorld()->GetTimeSeconds() < EncounterStartReactionUntil)
		{
			Movement->ClearMoveGoal();
			Movement->StopMovementImmediately();
			UpdateCoverPresentation(DeltaSeconds, false);
			return;
		}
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
	else if (ActiveBehavior == TerCompanionTags::Behavior_Investigate)
	{
		UpdateInvestigateBehavior();
	}
	else if (ActiveBehavior == TerCompanionTags::Behavior_Startled)
	{
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
	}
	else if (ActiveBehavior == TerCompanionTags::Behavior_ReturnToOwner)
	{
		Movement->MaxSpeed = CatchUpSpeed;
		Movement->SetMoveGoal(GetReturnLocation());

		if ((!bReturningViaLastSeenLocation || bLeaderVisible) &&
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
	else
	{
		const float DistanceToLeader = FVector::Dist(GetActorLocation(), Leader->GetActorLocation());
		const bool bCatchingUp = ActiveBehavior == TerCompanionTags::Behavior_CatchUp || DistanceToLeader > CatchUpDistance;
		Movement->MaxSpeed = bCatchingUp ? CatchUpSpeed : FollowSpeed;
		const FVector ReturnLocation = GetReturnLocation();
		if (bReturningViaLastSeenLocation)
		{
			FollowArrivalPhase = EFollowArrivalPhase::None;
			Movement->SetMoveGoal(ReturnLocation);
		}
		else
		{
			UpdateFollowArrival(DeltaSeconds, ReturnLocation);
		}

		if ((!bReturningViaLastSeenLocation || bLeaderVisible) && ActiveBehavior == TerCompanionTags::Behavior_CatchUp &&
			DistanceToLeader <= ResumeFollowDistance)
		{
			RemoveBehaviorRequest(TerSugetRequestIds::CatchUp);
			bReturningFromInterest = false;
			bReturningFromCombat = false;
			bReturningViaLastSeenLocation = false;
		}
	}
	UpdateCoverPresentation(DeltaSeconds, ActiveBehavior == TerCompanionTags::Behavior_Frightened);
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
		LastSeenLeaderLocation = Leader->GetActorLocation();
		// Return above the remembered player position rather than descending into their feet.
		LastSeenFlightHeightOffset = GetActorLocation().Z - LastSeenLeaderLocation.Z;
		bHasLastSeenLeaderLocation = true;
	}
}

void ATerSuget::BeginLastSeenReturn()
{
	UpdateLeaderSightMemory();
	LeaderSightCheckElapsed = 0.0f;
	bReturningViaLastSeenLocation = bHasLastSeenLeaderLocation;
}

FVector ATerSuget::GetReturnLocation()
{
	if (bReturningViaLastSeenLocation)
	{
		const FVector RememberedGoal = LastSeenLeaderLocation + FVector(0.0f, 0.0f, LastSeenFlightHeightOffset);
		// A visible moving player keeps updating this goal until the normal return completion distance.
		if (bLeaderVisible || !GetCompanionMovement()->IsAtLocation(RememberedGoal, GetCompanionMovement()->ArrivalRadius))
		{
			return RememberedGoal;
		}
		bReturningViaLastSeenLocation = false;
	}
	return GetFollowLocation();
}

void ATerSuget::UpdateInvestigateBehavior()
{
	if (!IsValid(InterestTarget))
	{
		RemoveBehaviorRequest(TerSugetRequestIds::Investigate);
		return;
	}

	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	if (bOrbitingInterest && !bMovingBetweenInterestPoints)
	{
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
		if (bInterestActionStarted && !SugetMesh->IsPlaying() && GetWorld()->GetTimeSeconds() >= HitReactionUntil)
		{
			bMovingBetweenInterestPoints = true;
			InterestOrbitAngle = FMath::Fmod(InterestOrbitAngle + FMath::Clamp(InterestOrbitStepAngle, 1.0f, 90.0f), 360.0f);
			CurrentInterestHeight = FMath::FRandRange(FMath::Min(InterestMinimumHeight, InterestHeight), InterestHeight);
			// Keep dancing/greeting throughout the hop; the next clip starts only after arrival.
			if (UAnimSequence* Animation = GetInterestAnimation())
			{
				SugetMesh->PlayAnimation(Animation, true);
			}
		}
	}

	if (!bOrbitingInterest || bMovingBetweenInterestPoints)
	{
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
		if (Movement->IsAtMoveGoal())
		{
			if (bMovingBetweenInterestPoints)
			{
				const FTerSugetPresentation* Presentation = StatePresentations.Find(ETerSugetPresentationState::OrbitInterest);
				// Keep the configured order, skipping optional empty second/third slots.
				InterestAnimationIndex = (InterestAnimationIndex + 1) % 3;
				if (InterestAnimationIndex == 1 && (!Presentation || !Presentation->AlternateAnimation))
				{
					InterestAnimationIndex = 2;
				}
				if (InterestAnimationIndex == 2 && (!Presentation || !Presentation->ThirdAnimation))
				{
					InterestAnimationIndex = 0;
				}
			}
			bOrbitingInterest = true;
			bMovingBetweenInterestPoints = false;
			bInterestActionStarted = false;
			Movement->ClearMoveGoal();
			Movement->StopMovementImmediately();
		}
	}

	if (IsValid(GetCompanionLeader()) &&
		FVector::DistSquared(GetActorLocation(), GetCompanionLeader()->GetActorLocation()) > FMath::Square(InterestAbandonDistance))
	{
		StartDelayedInterestBreak();
	}
	else if (bDistractionTimerActive)
	{
		bDistractionTimerActive = false;
		GetWorldTimerManager().ClearTimer(DistractionTimerHandle);
	}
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
	GetWorldTimerManager().SetTimer(DistractionTimerHandle, this, &ThisClass::RealizeLeaderIsGone, Delay, false);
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
	GetWorldTimerManager().SetTimer(StartledTimerHandle, this, &ThisClass::FinishStartledReaction,
		GetReactionDuration(ETerSugetPresentationState::StartledByLeaderLeaving), false);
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
	if (IsValid(StartledLookTarget))
	{
		const FRotator LocalLookRotation = GetActorTransform()
			.InverseTransformVectorNoScale(StartledLookTarget->GetActorLocation() - GetActorLocation()).Rotation();
		TargetRotation.Yaw += LocalLookRotation.Yaw;
		TargetRotation.Pitch += LocalLookRotation.Pitch;
	}
	else if (bAtCover && IsValid(GetCompanionLeader()))
	{
		const float PlayerYaw = (GetCompanionLeader()->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
		TargetRotation.Yaw = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, PlayerYaw);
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
		FVector LookLocation = GetCompanionLeader()->GetActorLocation();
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
		else
		{
			FRotator EyeRotation;
			GetCompanionLeader()->GetActorEyesViewPoint(LookLocation, EyeRotation);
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
			? GetCompanionLeader()->GetActorLocation() : GetCurrentInterestLocation();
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
			}
			const float FacingYaw = bNearPlayer ? GetLeaderFacingRotation().Yaw
				: (GetCompanionLeader()->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
			TargetRotation.Yaw += FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, FacingYaw);
		}
	}

	const bool bTimedIdleRotation = GetActiveBehaviorTag() == TerCompanionTags::Behavior_IdlePlay &&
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

void ATerSuget::UpdateFollowArrival(float DeltaSeconds, const FVector& FollowLocation)
{
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	const FVector ToGoal = FollowLocation - GetActorLocation();
	// A moving/turning player cancels the old arrival performance and resumes normal pursuit.
	if (FollowArrivalPhase != EFollowArrivalPhase::None &&
		FVector::DistSquared(FollowLocation, FollowArrivalAnchor) > FMath::Square(100.0f))
	{
		FollowArrivalPhase = EFollowArrivalPhase::None;
		Movement->SetSoftMoveGoal(FollowLocation, FollowBrakingDistance);
		return;
	}

	if (FollowArrivalPhase == EFollowArrivalPhase::None)
	{
		// Keep the original waiting area, but never cut off a moving arrival at its boundary.
		if (IsInsideFollowHoldArea() && Movement->Velocity.SizeSquared() <= FMath::Square(5.0f))
		{
			Movement->ClearMoveGoal();
			Movement->StopMovementImmediately();
			return;
		}
		if (ToGoal.SizeSquared() <= FMath::Square(FollowBrakingDistance) &&
			Movement->Velocity.SizeSquared() > FMath::Square(5.0f) &&
			FVector::DotProduct(Movement->Velocity, ToGoal) > 0.0f)
		{
			FollowArrivalAnchor = FollowLocation;
			FollowOvershootGoal = FollowLocation + Movement->Velocity.GetSafeNormal() * FollowOvershootDistance;
			FollowArrivalElapsed = 0.0f;
			FollowArrivalPhase = EFollowArrivalPhase::Passing;
		}
		else
		{
			Movement->SetSoftMoveGoal(FollowLocation, FollowBrakingDistance);
			return;
		}
	}

	if (FollowArrivalPhase == EFollowArrivalPhase::Passing)
	{
		FollowArrivalElapsed += DeltaSeconds;
		// Do not keep pushing into a wall if collision prevents reaching the overshoot point.
		if (Movement->IsAtLocation(FollowOvershootGoal, 2.0f) || FollowArrivalElapsed >= 3.0f)
		{
			FollowArrivalPhase = EFollowArrivalPhase::Returning;
		}
		else
		{
			Movement->SetSoftMoveGoal(FollowOvershootGoal, FollowBrakingDistance);
			return;
		}
	}

	Movement->MaxSpeed = FMath::Min(Movement->MaxSpeed, 60.0f);
	Movement->SetSoftMoveGoal(FollowLocation, 60.0f, 60.0f);
	if (Movement->IsAtLocation(FollowLocation, 1.0f))
	{
		FollowArrivalPhase = EFollowArrivalPhase::None;
		Movement->ClearMoveGoal();
		Movement->StopMovementImmediately();
	}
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
