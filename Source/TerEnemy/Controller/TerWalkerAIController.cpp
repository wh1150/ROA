#include "TerWalkerAIController.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AIPerceptionComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "StateTree.h"
#include "Ability/TerGA_EnemyAttack.h"
#include "Character/TerWalkerCharacter.h"
#include "Common/TerWalkerSquadSubsystem.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerAttackMessage.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Ability/TerGA_EnemyCharge.h"
#include "Navigation/CrowdFollowingComponent.h"
#include "Combat/Message/TerEnemyPlayerLostMessage.h"
#include "GameFramework/GameplayMessageSubsystem.h"

ATerWalkerAIController::ATerWalkerAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UCrowdFollowingComponent>(TEXT("PathFollowingComponent")))
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	
	UCrowdFollowingComponent* CrowdFollowing = CastChecked<UCrowdFollowingComponent>(GetPathFollowingComponent());
	CrowdFollowing->SetCrowdObstacleAvoidance(true, false);
	CrowdFollowing->SetCrowdSeparation(true, false);
	CrowdFollowing->SetCrowdSeparationWeight(2.f, false);
	CrowdFollowing->SetCrowdCollisionQueryRange(600.f, false);
	CrowdFollowing->SetCrowdAvoidanceQuality(ECrowdAvoidanceQuality::Medium, false);
	CrowdFollowing->SetCrowdRotateToVelocity(false);
	
	AIPerception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("AIPerception"));
	SetPerceptionComponent(*AIPerception);
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	
	SightConfig->SightRadius = 1500.f;
	SightConfig->LoseSightRadius = 1800.f;
	SightConfig->PeripheralVisionAngleDegrees = 180.f;
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = false;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->AutoSuccessRangeFromLastSeenLocation = -1.f;
	
	AIPerception->ConfigureSense(*SightConfig);
	AIPerception->SetDominantSense(SightConfig->GetSenseImplementation());
	AIPerception->OnTargetPerceptionUpdated.AddDynamic(this, &ATerWalkerAIController::OnTargetPerceptionUpdated);
	
	StateTreeAIComponent = CreateDefaultSubobject<UStateTreeAIComponent>(TEXT("StateTree"));
	StateTreeAIComponent->SetStartLogicAutomatically(false);
}

void ATerWalkerAIController::SendAIEvent(const FGameplayTag EventTag) const
{
	if (!IsValid(StateTreeAIComponent)) return;
	StateTreeAIComponent->SendStateTreeEvent(EventTag);
}

void ATerWalkerAIController::SetCombatTarget(ACharacter* Player)
{
	ATerCharacter* NewTarget = Cast<ATerCharacter>(Player);
	if (!IsValid(NewTarget) || !NewTarget->GetAbilitySystemComponent()) return;
	if (NewTarget->GetAbilitySystemComponent()->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)) return;
	if (TargetPlayer == Player) return;
	
	ClearPlayerDeathSubscription();
	TargetPlayer = NewTarget;
	SetActorTickEnabled(true);
	SetFocus(Player, EAIFocusPriority::Gameplay);
	
	// 플레이어 공격 시 회피를 위해 메시지를 구독
	if (!PlayerAttackListener.IsValid())
	{
		PlayerAttackListener = UGameplayMessageSubsystem::Get(this)
			.RegisterListener<FTerPlayerAttackStartedMessage>(TerPlayerTags::Message_Player_AttackStarted, this, &ThisClass::HandlePlayerAttackStarted);
	}
	
	// 플레이어 사망 태그 구독
	PlayerDeathAbilitySystem = TargetPlayer->GetAbilitySystemComponent();
	PlayerDeathHandle = PlayerDeathAbilitySystem.Get()
		->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(this, &ThisClass::HandlePlayerDeathChanged);
	
	SendAIEvent(TerEnemyNativeGameplayTags::Enemy_PlayerDetected);
};

bool ATerWalkerAIController::StartApproach()
{
	if (!IsValid(TargetPlayer)) return false;
	
	ControlledEnemy->GetCharacterMovement()->bUseControllerDesiredRotation = true;
	ControlledEnemy->GetCharacterMovement()->bOrientRotationToMovement = false;
	ControlledEnemy->GetCharacterMovement()->MaxWalkSpeed = ControlledEnemy->DefaultWalkSpeed;
	
	EPathFollowingRequestResult::Type Result = MoveToActor(TargetPlayer, 150.f);
	if (Result == EPathFollowingRequestResult::Failed || !ControlledEnemy->TryCalculateAttackStartDistance(CurrentMinAttackStartDistance))
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachFailed);
		return false;
	}
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachFinished);
		return true;
	}
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		ApproachRequestID = GetCurrentMoveRequestID();
	}
	
	GetWorld()->GetTimerManager().SetTimer(CheckApproachDistanceTimerHandle, this, &ATerWalkerAIController::CheckApproachDistance, 0.1f, true);
	return true;
}

bool ATerWalkerAIController::StartChase()
{
	if (!IsValid(TargetPlayer)) return false;
	
	ControlledEnemy->GetCharacterMovement()->bUseControllerDesiredRotation = true;
	ControlledEnemy->GetCharacterMovement()->MaxWalkSpeed = ControlledEnemy->DefaultWalkSpeed;
	
	EPathFollowingRequestResult::Type Result = MoveToActor(TargetPlayer, 150.f);
	if (Result == EPathFollowingRequestResult::Failed)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ChaseFailed);
		return false;
	}
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ChaseFinished);
	}
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		ChaseRequestID = GetCurrentMoveRequestID();
	}
	
	// Chase 중 플레이어가 너무 멀어지면 추격 취소 필요함.
	GetWorld()->GetTimerManager().SetTimer(CheckNeedChaseTimerHandle, this, &ATerWalkerAIController::CheckNeedChase, 0.1f, true);
	
	return true;
}

void ATerWalkerAIController::CheckApproachDistance()
{
	if (!IsValid(TargetPlayer))
	{
		StopMovement();
		GetWorld()->GetTimerManager().ClearTimer(CheckApproachDistanceTimerHandle);
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachFailed);
		return;
	}
	
	const FVector ToPlayer = TargetPlayer->GetActorLocation() - ControlledEnemy->GetActorLocation();
	const float TargetYaw = ToPlayer.Rotation().Yaw;
	const float YawError = FMath::Abs(FMath::FindDeltaAngleDegrees(ControlledEnemy->GetActorRotation().Yaw, TargetYaw));
	
	const float Dist = ToPlayer.Size2D();
	if (Dist > ControlledEnemy->MaxChaseDistance)
	{
		ApproachRequestID = FAIRequestID::InvalidRequest;
		StopMovement();
		ControlledEnemy->GetCharacterMovement()->bUseControllerDesiredRotation = false;
		GetWorld()->GetTimerManager().ClearTimer(CheckApproachDistanceTimerHandle);
		BroadcastPlayerLost();
		return;
	}
	if (Dist <= CurrentMinAttackStartDistance)
	{
		StopMovement();
		if (YawError <= 15.f)
		{
			ControlledEnemy->GetCharacterMovement()->bUseControllerDesiredRotation = false;
			GetWorld()->GetTimerManager().ClearTimer(CheckApproachDistanceTimerHandle);
			SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachFinished);
		}
	}
}

void ATerWalkerAIController::CheckNeedChase()
{
	if (!IsValid(TargetPlayer))
	{
		StopMovement();
		GetWorld()->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);
		return;
	}

	const float Dist = (TargetPlayer->GetActorLocation() - ControlledEnemy->GetActorLocation()).Size2D();
	const float RemainingDistance = FVector::Dist2D(ControlledEnemy->GetActorLocation(), CurrentStrafeGoal);
	const float DecisionDistance = 20.f + ControlledEnemy->StrafeWalkSpeed * 0.3f;
	
	// Strafe 중 목적지에 도착하기 전에 행동 선택
	if (StrafeRequestID.IsValid() && RemainingDistance <= DecisionDistance)
	{
		const float ApproachProbability = 0.25 + 0.5 * ControlledEnemy->Aggressiveness;
		StrafeRequestID = FAIRequestID::InvalidRequest;
		if (FMath::RandRange(0.0, 1.0) < ApproachProbability)
		{
			GetWorld()->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);
			StopMovement();
			SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachRequested);
		}
		else StartStrafe();
		return;
	}
	
	// Strafe 중 거리가 멀어졌을 때 Chase한다. 이 함수는 Chase 중일 때도 호출되므로 Chase 중 Chase가 다시 발생하지 않아야 함.
	if (StrafeRequestID.IsValid() && Dist >= ControlledEnemy->NeedChaseDistance && Dist < ControlledEnemy->MaxChaseDistance)
	{
		StrafeRequestID = FAIRequestID::InvalidRequest;
		GetWorld()->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);
		StopMovement();
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_NeedChase);
		return;
	}
	if (Dist > ControlledEnemy->MaxChaseDistance)
	{
		StrafeRequestID = FAIRequestID::InvalidRequest;
		ChaseRequestID = FAIRequestID::InvalidRequest;
		GetWorld()->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);
		StopMovement();
		BroadcastPlayerLost();
	}
}

bool ATerWalkerAIController::StartBackStep()
{
	ControlledEnemy->GetCharacterMovement()->bUseControllerDesiredRotation = true;
	ControlledEnemy->GetCharacterMovement()->MaxWalkSpeed = ControlledEnemy->StrafeWalkSpeed;
	
	const FVector CurrentLocation = ControlledEnemy->GetActorLocation();
	const FVector Backward = -ControlledEnemy->GetActorForwardVector() * FMath::RandRange(200.f, 300.f);
	const FVector SideOffset = ControlledEnemy->GetActorRightVector() * FMath::FRandRange(-100.0f, 100.0f);

	const FVector TargetLocation = CurrentLocation + Backward + SideOffset;

	FAIMoveRequest MoveRequest(TargetLocation);
	MoveRequest.SetAcceptanceRadius(20.f);
	FPathFollowingRequestResult Result = MoveTo(MoveRequest);
	
	if (Result.Code == EPathFollowingRequestResult::Failed)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_BackStepFailed);
		return false;
	}
	if (Result.Code == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_BackStepFinished);
	}
	if (Result.Code == EPathFollowingRequestResult::RequestSuccessful)
	{
		GetPathFollowingComponent()->SetStopMovementOnFinish(false);
		BackStepRequestID = Result.MoveId;
	}

	return true;
}

bool ATerWalkerAIController::StartStrafe()
{
	if (!IsValid(TargetPlayer)) return false;
	
	ControlledEnemy->GetCharacterMovement()->bUseControllerDesiredRotation = true;
	ControlledEnemy->GetCharacterMovement()->MaxWalkSpeed = ControlledEnemy->StrafeWalkSpeed;
	
	const FVector EnemyLocation = ControlledEnemy->GetActorLocation();
	const FVector PlayerLocation = TargetPlayer->GetActorLocation();
	const FVector ToEnemy = EnemyLocation - PlayerLocation;
	const FVector Direction = ToEnemy.GetSafeNormal();
	const float Distance = ToEnemy.Size2D();
	
	const float OrbitRadius = FMath::Clamp(Distance, 350.f, 450.f);
	float Angle = FMath::RandRange(30.f, 100.f);
	if (FMath::RandBool()) Angle *= -1;
	const FVector RotateDirection = Direction.RotateAngleAxis(Angle, FVector::UpVector);
	
	FVector TargetLocation = PlayerLocation + RotateDirection * OrbitRadius;
	CurrentStrafeGoal = TargetLocation;
	const EPathFollowingRequestResult::Type Result = MoveToLocation(TargetLocation, 20.f, false, true, true, true);
	
	if (Result == EPathFollowingRequestResult::Failed)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_StrafeFailed);
		return false;
	}
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_StrafeFinished);
		return true;
	}
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		GetPathFollowingComponent()->SetStopMovementOnFinish(false);
		StrafeRequestID = GetCurrentMoveRequestID();
	}
	
	// Strafe 중 플레이어가 너무 멀어지는 경우 체크
	GetWorld()->GetTimerManager().SetTimer(CheckNeedChaseTimerHandle, this, &ATerWalkerAIController::CheckNeedChase, 0.1f, true);
	return true;
}

bool ATerWalkerAIController::DecideAndRequestApproachOrStrafe()
{
	if (!IsValid(TargetPlayer)) return false;
	
	ControlledEnemy->GetCharacterMovement()->bUseControllerDesiredRotation = false;
	ControlledEnemy->GetCharacterMovement()->MaxWalkSpeed = ControlledEnemy->DefaultWalkSpeed;
	
	ChaseRequestID = FAIRequestID::InvalidRequest;
	StopMovement();
	
	const float ApproachProbability = 0.25 + 0.5 * ControlledEnemy->Aggressiveness;
	if (FMath::RandRange(0.0, 1.0) < ApproachProbability)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ApproachRequested);
	}
	else
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_StrafeRequested);
	}
	
	return true;
}

void ATerWalkerAIController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	Super::OnMoveCompleted(RequestID, Result);
	if (!IsValid(ControlledEnemy)) return;
	
	// ReturnHome에서 TargetPlayer를 nullptr 처리하므로 먼저 확인한다.
	if (ReturnHomeRequestID.IsValid() && RequestID == ReturnHomeRequestID)
	{
		ReturnHomeRequestID = FAIRequestID::InvalidRequest;
		SendAIEvent(Result.IsSuccess() ? TerEnemyNativeGameplayTags::Enemy_ReturnHomeFinished : TerEnemyNativeGameplayTags::Enemy_ReturnHomeFailed);
		return;
	}
	
	// Charge 이동 종료 시 Delegate 활성
	if (ChargeRequestID.IsValid() && RequestID == ChargeRequestID)
	{
		ChargeRequestID = FAIRequestID::InvalidRequest;
		OnChargeMoveFinished.ExecuteIfBound(Result);
		return;
	}
	
	if (!IsValid(TargetPlayer)) return;

	const bool bApproachCompleted = ApproachRequestID.IsValid() && RequestID == ApproachRequestID;
	const bool bBackStepCompleted = BackStepRequestID.IsValid() && RequestID == BackStepRequestID;
	const bool bStrafeCompleted = StrafeRequestID.IsValid() && RequestID == StrafeRequestID;
	const bool bChaseCompleted = ChaseRequestID.IsValid() && RequestID == ChaseRequestID;
	if (!bApproachCompleted && !bBackStepCompleted && !bStrafeCompleted && !bChaseCompleted) return;
	
	GetWorld()->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);
	
	const float Distance = (ControlledEnemy->GetActorLocation() - TargetPlayer->GetActorLocation()).Size2D();
	if (Distance > ControlledEnemy->MaxChaseDistance)
	{
		BroadcastPlayerLost();
		return;
	}
	
	if (bApproachCompleted)
	{
		ApproachRequestID = FAIRequestID::InvalidRequest;
		SendAIEvent(Result.IsSuccess() ? TerEnemyNativeGameplayTags::Enemy_ApproachFinished : TerEnemyNativeGameplayTags::Enemy_ApproachFailed);
	}
	else if (bBackStepCompleted)
	{
		BackStepRequestID = FAIRequestID::InvalidRequest;
		SendAIEvent(Result.IsSuccess() ? TerEnemyNativeGameplayTags::Enemy_BackStepFinished : TerEnemyNativeGameplayTags::Enemy_BackStepFailed);
	}
	else if (bStrafeCompleted)
	{
		StrafeRequestID = FAIRequestID::InvalidRequest;
		SendAIEvent(Result.IsSuccess() ? TerEnemyNativeGameplayTags::Enemy_StrafeFinished : TerEnemyNativeGameplayTags::Enemy_StrafeFailed);
	}
	else if (bChaseCompleted)
	{
		ChaseRequestID = FAIRequestID::InvalidRequest;
		SendAIEvent(Result.IsSuccess() ? TerEnemyNativeGameplayTags::Enemy_ChaseFinished : TerEnemyNativeGameplayTags::Enemy_ChaseFailed);
	}
}

void ATerWalkerAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	
	if (!IsValid(InPawn)) return;
	if (!IsValid(StateTreeAIComponent)) return;
	if (IsValid(StateTreeAsset))
	{
		StateTreeAIComponent->SetStateTree(StateTreeAsset);
	}
	
	ControlledEnemy = Cast<ATerWalkerCharacter>(InPawn);
	if (!ControlledEnemy) return;
	AIPerception->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &ThisClass::OnTargetPerceptionUpdated);
	AIPerception->SetSenseEnabled(UAISense_Sight::StaticClass(), true);
	StateTreeAIComponent->StartLogic();
}

void ATerWalkerAIController::OnUnPossess()
{
	CleanupPossession();
	Super::OnUnPossess();
}

void ATerWalkerAIController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CleanupPossession();
	Super::EndPlay(EndPlayReason);
}

void ATerWalkerAIController::ClearPlayerDeathSubscription()
{
	if (UAbilitySystemComponent* ASC = PlayerDeathAbilitySystem.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved).Remove(PlayerDeathHandle);
	}
	PlayerDeathHandle.Reset();
	PlayerDeathAbilitySystem.Reset();
}

void ATerWalkerAIController::CleanupPossession()
{
	if (IsValid(StateTreeAIComponent)) StateTreeAIComponent->StopLogic(TEXT("Unpossess"));
	PlayerAttackListener.Unregister();
	ClearPlayerDeathSubscription();
	CancelCombatMovement();
	GetWorld()->GetTimerManager().ClearTimer(CheckPlayerInZOffsetTimerHandle);
	GetWorld()->GetTimerManager().ClearTimer(PlayerDeathReturnHomeTimerHandle);
	OnChargeMoveFinished.Unbind();
	if (IsValid(AIPerception))
	{
		AIPerception->OnTargetPerceptionUpdated.RemoveDynamic(this, &ThisClass::OnTargetPerceptionUpdated);
		AIPerception->SetSenseEnabled(UAISense_Sight::StaticClass(), false);
		AIPerception->ForgetAll();
	}
	ClearFocus(EAIFocusPriority::Gameplay);
	SetActorTickEnabled(false);
	if (IsValid(ControlledEnemy)) ControlledEnemy->TargetPlayer = nullptr;
	TargetPlayer = nullptr;
	ControlledEnemy = nullptr;
}

void ATerWalkerAIController::BroadcastPlayerLost()
{
	if (!IsValid(ControlledEnemy)) return;
	SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ReturnHomeRequested);
	const FTerEnemyPlayerLostMessage Message = {ControlledEnemy};
	UGameplayMessageSubsystem::Get(GetWorld()).BroadcastMessage(TerCombatGameplayTags::Event_PlayerLost, Message);
}

void ATerWalkerAIController::OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (!IsValid(Actor) || !IsValid(ControlledEnemy) || !ControlledEnemy->CombatComponent || ControlledEnemy->CombatComponent->IsDead()) return;
	if (Stimulus.Type != UAISense::GetSenseID<UAISense_Sight>()) return;
	
	ATerCharacter* Player = Cast<ATerCharacter>(Actor);
	if (!Player) return;
	
	// 플레이어와 높이 차로 감지 상실 시 복귀 요청
	if (!Stimulus.WasSuccessfullySensed())
	{
		if (Player == TargetPlayer && IsValid(ControlledEnemy) && !ControlledEnemy->IsTargetWithinSightHeight(Player))
		{
			BroadcastPlayerLost();
		}
		return;
	}
	
	if (UTerWalkerSquadSubsystem* SquadSubsystem = GetWorld()->GetSubsystem<UTerWalkerSquadSubsystem>())
	{
		SquadSubsystem->ReportPlayerDetected(ControlledEnemy, Player);
	}
}

// 플레이어가 근거리에서 공격 시 회피율에 따라 Dodge
void ATerWalkerAIController::HandlePlayerAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message)
{
	if (!IsValid(TargetPlayer) || !IsValid(ControlledEnemy)) return;
	if ((TargetPlayer->GetActorLocation() - ControlledEnemy->GetActorLocation()).Size2D() <= ControlledEnemy->MinAvoidanceDistance)
	{
		if (FMath::RandRange(0.f, 1.f) <= ControlledEnemy->AvoidanceProbability)
		{
			SendAIEvent(TerEnemyNativeGameplayTags::Enemy_DodgeRequested);
		}
	}
}

// 플레이어 사망 시 Reset task 실행
void ATerWalkerAIController::HandlePlayerDeathChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (NewCount <= 0 || !IsValid(ControlledEnemy)) return;
	
	ControlledEnemy->bPlayerDead = true;
	
	// 3초 후 복귀 처리
	FTimerDelegate ReturnHomeDelegate;
	ReturnHomeDelegate.BindWeakLambda(this, [this]()
	{
		if (!IsValid(ControlledEnemy) || ControlledEnemy->CombatComponent->IsDead()) return;
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ReturnHomeRequested);
	});

	GetWorld()->GetTimerManager().SetTimer(PlayerDeathReturnHomeTimerHandle, ReturnHomeDelegate, 3.f, false);
}

// Approach/Chase 타이머, 모든 이동 RequestID 및 이동 정리.
void ATerWalkerAIController::CancelCombatMovement()
{
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CheckApproachDistanceTimerHandle);
		World->GetTimerManager().ClearTimer(CheckNeedChaseTimerHandle);
	}

	ApproachRequestID = FAIRequestID::InvalidRequest;
	BackStepRequestID = FAIRequestID::InvalidRequest;
	StrafeRequestID = FAIRequestID::InvalidRequest;
	ChaseRequestID = FAIRequestID::InvalidRequest;
	ReturnHomeRequestID = FAIRequestID::InvalidRequest;;
	ChargeRequestID = FAIRequestID::InvalidRequest;
	
	StopMovement();
	
	if (IsValid(ControlledEnemy))
	{
		ControlledEnemy->GetCharacterMovement()->StopMovementImmediately();
	}
}

bool ATerWalkerAIController::ReturnHome()
{
	if (!IsValid(ControlledEnemy)) return false;
	CancelCombatMovement();
	
	// GA 취소
	if (UAbilitySystemComponent* ASC = ControlledEnemy->GetAbilitySystemComponent())
	{
		const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(UTerGA_EnemyCharge::StaticClass());
		UTerGA_EnemyCharge* ChargeGA = Spec ? Cast<UTerGA_EnemyCharge>(Spec->GetPrimaryInstance()) : nullptr;
		if (ChargeGA) ChargeGA->AbortChargeGA();
		
		Spec = ASC->FindAbilitySpecFromClass(UTerGA_EnemyAttack::StaticClass());
		UTerGA_EnemyAttack* AttackGA = Spec ? Cast<UTerGA_EnemyAttack>(Spec->GetPrimaryInstance()) : nullptr;
		if (AttackGA) AttackGA->AbortAttackGA();
	}
	
	const EPathFollowingRequestResult::Type Result = MoveToLocation(ControlledEnemy->HomeLocation, 20.f, false, true, true, true);
	
	if (Result == EPathFollowingRequestResult::Failed)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ReturnHomeFailed);
	}
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ReturnHomeFinished);
	}
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		ReturnHomeRequestID = GetCurrentMoveRequestID();
	}
	
	ClearFocus(EAIFocusPriority::Gameplay);
	SetActorTickEnabled(false);
	PlayerAttackListener.Unregister();
	ClearPlayerDeathSubscription();
	TargetPlayer = nullptr;
	ControlledEnemy->TargetPlayer = nullptr;
	
	UCharacterMovementComponent* CM = ControlledEnemy->GetCharacterMovement();
	CM->bUseControllerDesiredRotation = false;
	CM->bOrientRotationToMovement = true;
	CM->MaxWalkSpeed = ControlledEnemy->DefaultWalkSpeed;
	GetWorld()->GetTimerManager().ClearTimer(CheckPlayerInZOffsetTimerHandle);
	
	if (UTerWalkerSquadSubsystem* SquadSubsystem = GetWorld()->GetSubsystem<UTerWalkerSquadSubsystem>())
	{
		const int32* SquadIndex = SquadSubsystem->EnemyToSquadIndex.Find(ControlledEnemy);
		if (SquadIndex && SquadSubsystem->Squads.IsValidIndex(*SquadIndex))
		{
			SquadSubsystem->Squads[*SquadIndex].bPlayerDiscovered = false;
		}
	}

	return true;
}

EPathFollowingRequestResult::Type ATerWalkerAIController::StartChargeMovement(float AcceptanceRadius)
{
	if (!IsValid(TargetPlayer)) return EPathFollowingRequestResult::Failed;

	ControlledEnemy->GetCharacterMovement()->bUseControllerDesiredRotation = true;
	ControlledEnemy->GetCharacterMovement()->bOrientRotationToMovement = false;

	const EPathFollowingRequestResult::Type Result = MoveToActor(TargetPlayer, AcceptanceRadius);
	ChargeRequestID = Result == EPathFollowingRequestResult::RequestSuccessful ? GetCurrentMoveRequestID() : FAIRequestID::InvalidRequest;
	return Result;
}

void ATerWalkerAIController::StopChargeMovement()
{
	ChargeRequestID = FAIRequestID::InvalidRequest;
	StopMovement();

	// 폰 Destroy 시 UnPossess가 ASC 정리(돌진 GA 종료)보다 먼저 와서 null일 수 있다.
	if (IsValid(ControlledEnemy))
	{
		ControlledEnemy->GetCharacterMovement()->StopMovementImmediately();
	}
}

// 사망 시 정리
void ATerWalkerAIController::HandleWalkerDeath()
{
	// 높이 검사, 예약된 플레이어 사망 후 복귀 중단.
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(CheckPlayerInZOffsetTimerHandle);
	TimerManager.ClearTimer(PlayerDeathReturnHomeTimerHandle);
	
	OnChargeMoveFinished.Unbind();
	CancelCombatMovement();
	PlayerAttackListener.Unregister();

	ClearPlayerDeathSubscription();

	ClearFocus(EAIFocusPriority::Gameplay);
	SetActorTickEnabled(false);

	TargetPlayer = nullptr;
	if (IsValid(ControlledEnemy))
	{
		ControlledEnemy->TargetPlayer = nullptr;
	}
	
	if (IsValid(AIPerception))
	{
		AIPerception->OnTargetPerceptionUpdated.RemoveDynamic(this, &ThisClass::OnTargetPerceptionUpdated);
		AIPerception->SetSenseEnabled(UAISense_Sight::StaticClass(), false);
		AIPerception->ForgetAll();
	}

	if (IsValid(StateTreeAIComponent))
	{
		StateTreeAIComponent->StopLogic(TEXT("Death"));
	}
}
