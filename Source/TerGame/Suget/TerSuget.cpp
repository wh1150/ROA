// Copyright Epic Games, Inc. All Rights Reserved.

#include "Suget/TerSuget.h"

#include "Suget/TerSugetFaceComponent.h"
#include "Suget/TerSugetExcitedNotesComponent.h"
#include "Suget/TerSugetEncounterEscapeComponent.h"
#include "Suget/TerSugetIdlePlayComponent.h"
#include "Suget/TerSugetChestDiscoveryComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/Component/TerCombatComponent.h"
#include "GameplayEffect.h"

#include "Suget/TerCompanionInterestComponent.h"
#include "Suget/TerCompanionMovementComponent.h"
#include "Suget/TerCompanionTags.h"
#include "Suget/StateTree/TerSugetStateTreeComponent.h"
#include "Suget/Scan/TerScanComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SceneComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Character.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Player/Combat/TerPlayerCombatStateComponent.h"
#include "Player/TerPlayerController.h"
#include "Player/TerPlayerTags.h"
#include "Physics/TerPhysics.h"
#include "Camera/PlayerCameraManager.h"
#include "UI/TargetInfo/TerTargetInfoMessages.h"
#include "UI/TargetInfo/TerTargetInfoTags.h"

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
	BehaviorStateTree = CreateDefaultSubobject<UTerSugetStateTreeComponent>(TEXT("BehaviorStateTree"));
	// 기존 BP에서 사용하는 엄폐 컴포넌트 이름과 프로퍼티를 유지한다.
	EncounterEscapeComponent = CreateDefaultSubobject<UTerSugetEncounterEscapeComponent>(TEXT("PeekCoverFinder"));
	PeekCoverFinder = EncounterEscapeComponent.Get();
	ScanComponent = CreateDefaultSubobject<UTerScanComponent>(TEXT("ScanComponent"));
	PingComponent = CreateDefaultSubobject<UTerSugetPingComponent>(TEXT("PingComponent"));
	ExcitedNotesComponent = CreateDefaultSubobject<UTerSugetExcitedNotesComponent>(TEXT("ExcitedNotesComponent"));
	ChestDiscoveryComponent = CreateDefaultSubobject<UTerSugetChestDiscoveryComponent>(TEXT("ChestDiscoveryComponent"));
	IdlePlayComponent = CreateDefaultSubobject<UTerSugetIdlePlayComponent>(TEXT("IdlePlayComponent"));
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

// --- 오버라이드 -----------------------------

void ATerSuget::Tick(float DeltaSeconds)
{
	// 핑 명령이 유지되는 동안에는 새 관심 행동을 요청하지 않는다.
	if (HasPingDestination() && !IsValid(GetCompanionLeader())) RecallToLeader();
	if (!HasPingDestination())
	{
		IdlePlayComponent->UpdateIdlePlayRequest(*this, TerSugetRequestIds::IdlePlay);
		UpdateInterestSight(DeltaSeconds);
	}
	Super::Tick(DeltaSeconds);
	UpdateHardLeashRecovery();
	if (!HasPingDestination()) BehaviorStateTree->SelectBehavior();
	if (HitReactionUntil > 0.0)
	{
		UpdateHitDodge(DeltaSeconds);
	}
	if (GetWorld()->GetTimeSeconds() < HitReactionUntil)
	{
		ExcitedNotesComponent->ClearExcitedNotes();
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
	if (HasPingDestination())
	{
		SetPresentationState(ETerSugetPresentationState::Idle);
		UpdatePingMovement(DeltaSeconds);
		UpdatePlayerCollision();
		return;
	}
	// 선택된 행동을 진행한 뒤, 그 결과를 호버·표정·음표에 반영한다.
	BehaviorStateTree->TickBehavior(DeltaSeconds);
	UpdateFollowStuckRecovery();
	UpdateFollowDistanceRecovery();
	UpdatePlayerCollision();
	UpdateFollowHover(DeltaSeconds);
	UpdateStatePresentation();
	UpdateExcitedNotes(DeltaSeconds);
	UpdateIdleDialogue();
}

void ATerSuget::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateMeshVisibility();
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

bool ATerSuget::ReceiveCombatHit(const FTerCombatHitRequest& Request)
{
	const FGameplayEffectSpecHandle* Specs[] =
	{
		&Request.DamageSpec, &Request.PoiseDamageSpec, &Request.KnockbackSpec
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

void ATerSuget::SetCompanionLeader(AActor* NewLeader)
{
	const bool bLeaderChanged = NewLeader != GetCompanionLeader();
	if (bLeaderChanged)
	{
		EncounterEscapeComponent->SetLeaderCombat(false);
		EncounterEscapeComponent->CancelSearch();
		EncounterEscapeComponent->ResetCoverValidation();
		if (PingComponent->ClearDestination())
		{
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
	if (bLeaderChanged && HasActorBegunPlay())
	{
		SyncLeaderCombat();
	}
}

// --- 고유 함수 -----------------------------

// --- 컴포넌트 호출 함수 -----------------------------

bool ATerSuget::MoveToPing(FVector Location, FVector SurfaceNormal, bool bSurfaceDestination)
{
	if (bEncounterActive || (!HasPingDestination() && BehaviorStateTree->IsPaused()) ||
		!PingComponent->MoveToPing(Location, SurfaceNormal, bSurfaceDestination))
	{
		return false;
	}

	SetPresentationState(ETerSugetPresentationState::Idle);
	UpdatePingMovement(0.0f);
	return true;
}

void ATerSuget::RecallToLeader()
{
	EncounterEscapeComponent->CancelSearch();
	if (PingComponent->ClearDestination())
	{
		BehaviorStateTree->ResumeLogic(TEXT("Player recalled Suget"));
	}
	GetCompanionMovement()->ClearMoveGoal();
	GetCompanionMovement()->StopMovementImmediately();
	if (!IsValid(GetCompanionLeader())) return;
	IdlePlayComponent->StopIdlePlay(*this);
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

void ATerSuget::NoticeInteractable(AActor* Interactable, FVector InterestLocation)
{
	ChestDiscoveryComponent->NoticeInteractable(Interactable, InterestLocation, TerSugetRequestIds::Investigate);
}

void ATerSuget::NotifyEncounterStarted(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation)
{
	RegisterThreat(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
}

void ATerSuget::NotifyEncounterEnded()
{
	EncounterEscapeComponent->NotifyEncounterEnded();
}

void ATerSuget::RegisterThreat(AActor* ThreatActor, FVector SuggestedHideLocation, bool bHasSuggestedHideLocation)
{
	EncounterEscapeComponent->RegisterThreat(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
}

void ATerSuget::UnregisterThreat(AActor* ThreatActor)
{
	EncounterEscapeComponent->UnregisterThreat(ThreatActor);
}

// --- 게터 -----------------------------

bool ATerSuget::CanScan() const
{
	return GetActiveBehaviorTag() != TerCompanionTags::Behavior_Investigate;
}

bool ATerSuget::HasPingDestination() const
{
	return PingComponent->HasPingDestination();
}

FVector ATerSuget::GetPingLocation() const
{
	return PingComponent->GetPingLocation();
}

ETerSugetPingRouteStatus ATerSuget::GetPingRouteStatus() const
{
	return PingComponent->GetPingRouteStatus();
}

// --- 생명주기 -----------------------------

void ATerSuget::BeginPlay()
{
	Super::BeginPlay();
	UpdateMeshVisibility();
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

	// 다른 행동 요청이 끝나면 추종 상태로 돌아갈 수 있게 기본 요청을 등록한다.
	FTerCompanionBehaviorRequest FollowRequest;
	FollowRequest.RequestId = TerSugetRequestIds::Follow;
	FollowRequest.BehaviorTag = TerCompanionTags::Behavior_Follow;
	SubmitBehaviorRequest(FollowRequest);

	const float DialogueDelay = FMath::FRandRange(IdleDialogueDelayRange.X, IdleDialogueDelayRange.Y);
	NextIdleDialogueAt = GetWorld()->GetTimeSeconds() + DialogueDelay;
	SetPresentationState(ETerSugetPresentationState::Idle);
	BehaviorStateTree->StartBehavior();
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		BossEncounterListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerTargetInfoTags::Message_BossEncounter_Started, this, &ThisClass::HandleBossEncounterStarted);
		LeaderCombatStateListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_CombatState, this, &ThisClass::HandleLeaderCombatState);
		LeaderCombatOpponentsListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::Message_CombatOpponents, this, &ThisClass::HandleLeaderCombatOpponents);
	}
	SyncLeaderCombat();
}

void ATerSuget::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	BossEncounterListener.Unregister();
	LeaderCombatStateListener.Unregister();
	LeaderCombatOpponentsListener.Unregister();
	EncounterEscapeComponent->CancelSearch();
	PingComponent->ClearDestination();
	if (ATerPlayerController* LeaderController = RegisteredLeaderController.Get())
	{
		LeaderController->UnregisterActiveSuget(this);
	}
	RegisteredLeaderController.Reset();

	Super::EndPlay(EndPlayReason);
}

// --- 핑 내부 처리 -----------------------------

// 유효한 핑이 들어오면 기존 엄폐 탐색을 취소하고, 첫 명령에서 행동 선택을 일시 정지한다.
void ATerSuget::PrepareForPing()
{
	EncounterEscapeComponent->CancelSearch();
	if (!HasPingDestination())
	{
		BehaviorStateTree->PauseLogic(TEXT("Player ping command"));
		IdlePlayComponent->StopIdlePlay(*this);
		ExcitedNotesComponent->ClearExcitedNotes();
		// Remove the old follow hover offset before the command takes over the visual.
		GetVisualRoot()->SetRelativeLocation(DefaultVisualRelativeLocation);
		FollowHoverWeight = 0.0f;
	}
}

void ATerSuget::UpdatePingMovement(float DeltaSeconds)
{
	PingComponent->UpdatePingMovement(DeltaSeconds, CatchUpSpeed);
	UpdateCoverPresentation(DeltaSeconds, false);
	// Keep the StateTree paused after arrival so neither follow nor interest can reclaim the goal.
}

// --- 추종 복구 -----------------------------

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
	// Retry at most once per two seconds if every candidate is obstructed or on screen.
	Movement->ResetBlockedMoveTime();
	TeleportNearLeaderOffscreen();
}

void ATerSuget::UpdateFollowDistanceRecovery()
{
	const FGameplayTag Behavior = GetActiveBehaviorTag();
	if (Behavior == TerCompanionTags::Behavior_Investigate || Behavior == TerCompanionTags::Behavior_IdlePlay ||
		(ScanComponent && ScanComponent->IsScanActive()))
	{
		bTeleportOnFollowResume = true;
		FarFromLeaderSince = -1.0;
		return;
	}
	if (bEncounterActive) bTeleportOnFollowResume = false;
	const AActor* Leader = GetCompanionLeader();
	const bool bFollowing = Behavior == TerCompanionTags::Behavior_Follow || Behavior == TerCompanionTags::Behavior_CatchUp ||
		Behavior == TerCompanionTags::Behavior_ReturnToOwner;
	if (!bFollowing || bEncounterActive || !IsValid(Leader))
	{
		FarFromLeaderSince = -1.0;
		return;
	}
	const bool bSkipDelay = bTeleportOnFollowResume;
	bTeleportOnFollowResume = false;
	if (FVector::DistSquared(GetActorLocation(), Leader->GetActorLocation()) <= FMath::Square(FollowTeleportDistance))
	{
		FarFromLeaderSince = -1.0;
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (FarFromLeaderSince < 0.0) FarFromLeaderSince = Now;
	if (!bSkipDelay && Now - FarFromLeaderSince < FollowTeleportDelay) return;
	// Retry after another delay if every candidate near the player is obstructed or on screen.
	FarFromLeaderSince = -1.0;
	TeleportNearLeaderOffscreen();
}

void ATerSuget::UpdateHardLeashRecovery()
{
	// Never pop into view while a cinematic owns the camera; the leash resumes once it ends.
	const ATerPlayerController* LeaderController = RegisteredLeaderController.Get();
	if (LeaderController && (LeaderController->bCinematicMode || LeaderController->HasCinematicOwner())) return;
	const AActor* Leader = GetCompanionLeader();
	const double Now = GetWorld()->GetTimeSeconds();
	if (!IsValid(Leader) || Now < NextHardLeashAttemptTime ||
		FVector::DistSquared(GetActorLocation(), Leader->GetActorLocation()) <= FMath::Square(HardLeashTeleportDistance))
	{
		return;
	}
	NextHardLeashAttemptTime = Now + 0.5;
	if (HasPingDestination()) RecallToLeader();
	if (TeleportNearLeaderOffscreen() && bEncounterActive)
	{
		// Hide from the new position instead of the cover chosen far away.
		EncounterEscapeComponent->CancelSearch();
		EncounterEscapeComponent->RequestCoverReevaluation();
	}
}

void ATerSuget::SyncLeaderCombat()
{
	const AActor* Leader = GetCompanionLeader();
	const UTerPlayerCombatStateComponent* Combat = IsValid(Leader)
		? Leader->FindComponentByClass<UTerPlayerCombatStateComponent>() : nullptr;
	const bool bInCombat = Combat && Combat->IsInCombat();
	EncounterEscapeComponent->SetLeaderCombat(bInCombat);
	if (bInCombat)
	{
		TArray<TObjectPtr<AActor>> Opponents;
		Combat->GetCombatOpponents(Opponents);
		EncounterEscapeComponent->UpdateLeaderOpponents(Opponents);
	}
}

void ATerSuget::HandleLeaderCombatState(FGameplayTag Channel, const FTerCombatStateMessage& Message)
{
	if (IsValid(Message.Instigator) && Message.Instigator == GetCompanionLeader())
	{
		EncounterEscapeComponent->SetLeaderCombat(Message.bInCombat);
	}
}

void ATerSuget::HandleLeaderCombatOpponents(FGameplayTag Channel, const FTerCombatOpponentsMessage& Message)
{
	if (IsValid(Message.Instigator) && Message.Instigator == GetCompanionLeader())
	{
		EncounterEscapeComponent->UpdateLeaderOpponents(Message.Opponents);
	}
}

void ATerSuget::HandleBossEncounterStarted(FGameplayTag Channel, const FTerBossEncounterMessage& Message)
{
	const AActor* Leader = GetCompanionLeader();
	if (!IsValid(Leader) || !Message.PlayerController || Message.PlayerController != RegisteredLeaderController.Get() ||
		FVector::DistSquared(GetActorLocation(), Leader->GetActorLocation()) <= FMath::Square(FollowTeleportDistance))
	{
		return;
	}
	if (HasPingDestination()) RecallToLeader();
	if (TeleportNearLeaderOffscreen())
	{
		// Hide from the new position instead of the cover chosen far away.
		EncounterEscapeComponent->CancelSearch();
		EncounterEscapeComponent->RequestCoverReevaluation();
	}
}

bool ATerSuget::IsVisibleToLeaderCamera(const FVector& Location, float Radius) const
{
	const ATerPlayerController* LeaderController = RegisteredLeaderController.Get();
	const APlayerCameraManager* Camera = LeaderController ? LeaderController->PlayerCameraManager.Get() : nullptr;
	if (!Camera) return false;
	const FVector CameraLocation = Camera->GetCameraLocation();
	const FVector Local = Camera->GetCameraRotation().UnrotateVector(Location - CameraLocation);
	if (Local.X <= -Radius) return false;
	int32 SizeX = 0, SizeY = 0;
	LeaderController->GetViewportSize(SizeX, SizeY);
	const float Aspect = SizeX > 0 && SizeY > 0 ? static_cast<float>(SizeX) / SizeY : 16.0f / 9.0f;
	const float TanX = FMath::Tan(FMath::DegreesToRadians(Camera->GetFOVAngle() * 0.5f));
	const float Depth = FMath::Max(Local.X, 0.0f);
	if (FMath::Abs(Local.Y) - Radius > Depth * TanX || FMath::Abs(Local.Z) - Radius > Depth * TanX / Aspect)
		return false;
	// Inside the view frustum, a spot is hidden only behind geometry.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SugetTeleportSight), false, this);
	Params.AddIgnoredActor(GetCompanionLeader());
	return !GetWorld()->LineTraceTestByChannel(CameraLocation, Location, ECC_Visibility, Params);
}

bool ATerSuget::TeleportNearLeaderOffscreen()
{
	const AActor* Leader = GetCompanionLeader();
	if (!IsValid(Leader)) return false;
	const FVector Origin = Leader->GetActorLocation();
	const FRotator Facing = GetLeaderFacingRotation();
	const float Radius = GetCollisionComponent()->GetScaledSphereRadius() + 5.0f;
	const FCollisionShape Shape = FCollisionShape::MakeSphere(Radius);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(SugetStuckRecovery), false, this);
	QueryParams.AddIgnoredActor(Leader);
	FCollisionResponseContainer Responses = GetCollisionComponent()->GetCollisionResponseToChannels();
	Responses.SetResponse(ECC_Pawn, ECR_Block);
	Responses.SetResponse(TerObjectType::Player, ECR_Block);
	const FCollisionResponseParams ResponseParams(Responses);
	const ECollisionChannel Channel = GetCollisionComponent()->GetCollisionObjectType();
	// Nearest rings first; each ring starts behind the player and alternates sides toward the front.
	for (float Distance : {150.0f, 300.0f, 500.0f, 800.0f})
	for (int32 Step = 0; Step < 12; ++Step)
	{
		const float Yaw = 180.0f + (Step % 2 ? 30.0f : -30.0f) * ((Step + 1) / 2);
		const FVector Candidate = Origin +
			Facing.RotateVector(FVector(Distance, 0.0f, FollowOffset.Z).RotateAngleAxis(Yaw, FVector::UpVector));
		// The visuals extend past the collision sphere, so keep a wider margin off screen.
		if (IsVisibleToLeaderCamera(Candidate, Radius * 2.0f)) continue;
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, Origin, Candidate, FQuat::Identity,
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
	return false;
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

ETerSugetIdlePlay ATerSuget::GetIdlePlayAction() const
{
	return IdlePlayComponent->GetAction();
}

bool ATerSuget::UpdateIdlePlay(float DeltaSeconds)
{
	return IdlePlayComponent->UpdateIdlePlay(*this, DeltaSeconds, TerSugetRequestIds::IdlePlay);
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

// --- 외형 및 상태 연출 -----------------------------

void ATerSuget::UpdateMeshVisibility()
{
	const bool bHasSkeletalMesh = SugetMesh->GetSkeletalMeshAsset() != nullptr;
	SugetMesh->SetVisibility(bHasSkeletalMesh);
	PlaceholderMesh->SetVisibility(!bHasSkeletalMesh);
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
	if (NewState != ETerSugetPresentationState::OrbitInterest) ExcitedNotesComponent->ClearExcitedNotes();
}

// 관심 대상을 도는 상태에서만 음표 풀에 위치와 머티리얼을 공급한다.
void ATerSuget::UpdateExcitedNotes(float DeltaSeconds)
{
	if (PresentationState != ETerSugetPresentationState::OrbitInterest)
	{
		ExcitedNotesComponent->ClearExcitedNotes();
		return;
	}

	ExcitedNotesComponent->UpdateExcitedNotes(DeltaSeconds, GetVisualRoot()->GetComponentLocation(),
		GetActorScale3D().GetAbsMax(), ExcitedNoteMaterial.Get());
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

// --- 몬스터 조우 반응 -----------------------------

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

	if (bStartingEncounter || bHasSuggestedHideLocation)
	{
		EncounterEscapeComponent->SelectFrightenedDestination(ThreatActor, SuggestedHideLocation, bHasSuggestedHideLocation);
	}
	else
	{
		// A new monster prompts validation, not an unconditional replacement of the current cover.
		EncounterEscapeComponent->RequestCoverReevaluation();
	}

	FTerCompanionBehaviorRequest FrightenedRequest;
	FrightenedRequest.RequestId = TerSugetRequestIds::Frightened;
	FrightenedRequest.BehaviorTag = TerCompanionTags::Behavior_Frightened;
	FrightenedRequest.TargetLocation = HideLocation;
	FrightenedRequest.bUseTargetLocation = true;
	SubmitBehaviorRequest(FrightenedRequest);
}

void ATerSuget::HandleActiveBehaviorChanged(const FTerCompanionBehaviorRequest& PreviousRequest,
	const FTerCompanionBehaviorRequest& NewRequest)
{
	Super::HandleActiveBehaviorChanged(PreviousRequest, NewRequest);
	if (PreviousRequest.BehaviorTag == TerCompanionTags::Behavior_IdlePlay &&
		NewRequest.BehaviorTag != TerCompanionTags::Behavior_IdlePlay)
	{
		IdlePlayComponent->StopIdlePlay(*this);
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
	return !HasPingDestination() && !bEncounterActive && IsValid(GetCompanionLeader()) &&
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
	ChestDiscoveryComponent->UpdateInterestSight(DeltaSeconds, TerSugetRequestIds::Investigate);
}

void ATerSuget::HandleInterestSourceDetected(AActor* InterestActor, const FVector& InterestLocation)
{
	NoticeInteractable(InterestActor, InterestLocation);
}

void ATerSuget::PrepareCurrentBehavior(float DeltaSeconds)
{
	EncounterEscapeComponent->SetDebugEnabled(bShowCoverDebug);
	EncounterEscapeComponent->SetPeekLeanAngle(SidePeekLeanAngle);
	EncounterEscapeComponent->SetArrivalTolerance(CoverArrivalRadius);

	const UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	const AActor* Leader = GetCompanionLeader();
	if (!Movement || !IsValid(Leader))
	{
		FollowArrivalPhase = EFollowArrivalPhase::None;
		return;
	}

	const FGameplayTag ActiveBehavior = GetActiveBehaviorTag();
	const bool bFollowing = ActiveBehavior == TerCompanionTags::Behavior_Follow ||
		ActiveBehavior == TerCompanionTags::Behavior_CatchUp ||
		ActiveBehavior == TerCompanionTags::Behavior_ReturnToOwner;
	const bool bIdlePlaying = ActiveBehavior == TerCompanionTags::Behavior_IdlePlay;
	const bool bCanReturnToFollowLocation = bFollowing || (bIdlePlaying && IdlePlayComponent->IsReturningHome());
	const float DistanceToFollowLocation = bCanReturnToFollowLocation
		? FVector::Dist(GetActorLocation(), GetFollowLocation()) : 0.0f;

	// 추종 위치에서 멀어지면 플레이어를 마지막으로 본 위치를 먼저 확인한다.
	if (bCanReturnToFollowLocation && !bReturningViaLastSeenLocation &&
		DistanceToFollowLocation > ResumeFollowDistance)
	{
		BeginLastSeenReturn();
	}

	const bool bAtPeekCover = ActiveBehavior == TerCompanionTags::Behavior_Frightened && bUsingPeekCover &&
		CoverWaypointIndex == ActiveCover.MoveWaypoints.Num() - 1 && Movement->IsAtPreciseLocation(HideLocation);
	const bool bTracksLeaderSight = bFollowing || bIdlePlaying ||
		ActiveBehavior == TerCompanionTags::Behavior_Investigate || bAtPeekCover || bReturningViaLastSeenLocation;
	if (bTracksLeaderSight)
	{
		LeaderSightCheckElapsed += DeltaSeconds;
		if (LeaderSightCheckElapsed >= 0.05f)
		{
			LeaderSightCheckElapsed = 0.0f;
			UpdateLeaderSightMemory();
		}
	}

	// 이번 갱신에서 확인한 시야로 복귀 완료 여부를 판단한다.
	if (bCanReturnToFollowLocation && bReturningViaLastSeenLocation && bLeaderVisible &&
		DistanceToFollowLocation <= ResumeFollowDistance)
	{
		bReturningViaLastSeenLocation = false;
		FollowArrivalPhase = EFollowArrivalPhase::None;
	}

#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (bShowCoverDebug && bEncounterActive)
	{
		DrawDebugSphere(GetWorld(), Leader->GetActorLocation(),
			EncounterEscapeComponent->SearchRadius, 32, FColor::Blue, false, 0.0f, 0, 2.0f);
	}
#endif
}

void ATerSuget::UpdateFrightenedBehavior(float DeltaSeconds)
{
	EncounterEscapeComponent->UpdateFrightenedBehavior();
}

void ATerSuget::UpdateReturnToOwnerBehavior()
{
	UTerCompanionMovementComponent* Movement = GetCompanionMovement();
	AActor* Leader = GetCompanionLeader();
	const float DistanceToFollowLocation = FVector::Dist(GetActorLocation(), GetFollowLocation());
	Movement->MaxSpeed = CatchUpSpeed;
	Movement->SetMoveGoal(GetReturnLocation());

	if (!bReturningViaLastSeenLocation && DistanceToFollowLocation <= ResumeFollowDistance &&
		FVector::DistSquared(GetActorLocation(), Leader->GetActorLocation()) <= FMath::Square(ServiceUseDistance))
	{
		bReturningViaLastSeenLocation = false;
		RemoveBehaviorRequest(TerSugetRequestIds::ReturnToOwner);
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

void ATerSuget::FinishEncounterRecovery()
{
	if (EncounterEscapeComponent->HasThreats())
	{
		return;
	}

	EncounterEscapeComponent->CancelSearch();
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
		StartledLookTarget = EncounterEscapeComponent->FindClosestThreat(GetActorLocation());
	}
	else if (!bEncounterActive && GetActiveBehaviorTag() == TerCompanionTags::Behavior_Startled)
	{
		StartledLookTarget = GetCompanionLeader();
	}
	if (HasPingDestination())
	{
		// 이동 중에는 핑 위치를 보고, 도착하면 리더 쪽을 바라본다.
		const bool bArrived = Movement && Movement->IsAtPreciseLocation(PingComponent->GetMoveGoal());
		const FVector LookLocation = bArrived && IsValid(GetCompanionLeader()) ? LeaderLookLocation : GetPingLocation();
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
		IdlePlayComponent->ApplyLookRotation(*this, LeaderLookLocation, TargetRotation);
		RotationInterpSpeed = 5.0f;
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

	const bool bTimedIdleRotation = !HasPingDestination() && GetActiveBehaviorTag() == TerCompanionTags::Behavior_IdlePlay &&
		IdlePlayComponent->UsesTimedRotation();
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
