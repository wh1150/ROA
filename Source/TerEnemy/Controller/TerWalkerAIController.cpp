#include "TerWalkerAIController.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AIPerceptionComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "StateTree.h"
#include "Character/TerWalkerCharacter.h"
#include "Squad/TerWalkerSquadSubsystem.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerAttackMessage.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Navigation/CrowdFollowingComponent.h"
#include "Combat/Message/TerEnemyPlayerLostMessage.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"

ATerWalkerAIController::ATerWalkerAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UCrowdFollowingComponent>(TEXT("PathFollowingComponent")))
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	
	UCrowdFollowingComponent* CrowdFollowing = CastChecked<UCrowdFollowingComponent>(GetPathFollowingComponent());
	CrowdFollowing->SetCrowdObstacleAvoidance(true, false);
	CrowdFollowing->SetCrowdSeparation(true, false);
	CrowdFollowing->SetCrowdSeparationWeight(3.f, false);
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
	SightConfig->DetectionByAffiliation.bDetectNeutrals = false;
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

bool ATerWalkerAIController::SetCombatTarget(ACharacter* Player)
{
	const UAbilitySystemComponent* EnemyASC = IsValid(ControlledEnemy) ? ControlledEnemy->GetAbilitySystemComponent() : nullptr;
	if (EnemyASC && EnemyASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return false;
	}

	ATerCharacter* NewTarget = Cast<ATerCharacter>(Player);
	if (!IsValid(NewTarget) || !NewTarget->GetAbilitySystemComponent()
		|| NewTarget->GetAbilitySystemComponent()->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
		|| TargetPlayer == Player) return false;
	
	ClearPlayerDeathSubscription();
	GetWorld()->GetTimerManager().ClearTimer(PlayerDeathReturnHomeTimerHandle);
	TargetPlayer = NewTarget;
	if (IsValid(ControlledEnemy)) ControlledEnemy->bPlayerDead = false;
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
	
	return true;
};

ETeamAttitude::Type ATerWalkerAIController::GetTeamAttitudeTowards(const AActor& Other) const
{
	return Other.IsA<ATerCharacter>() ? ETeamAttitude::Hostile : ETeamAttitude::Neutral;
}

void ATerWalkerAIController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	Super::OnMoveCompleted(RequestID, Result);
	if (!IsValid(ControlledEnemy)) return;
	
	// ReturnHome에서 TargetPlayer를 nullptr 처리하므로 먼저 확인한다.
	if (ReturnHomeRequestID.IsValid() && RequestID == ReturnHomeRequestID)
	{
		ReturnHomeRequestID = FAIRequestID::InvalidRequest;
		if (Result.IsSuccess() && TryReacquirePerceivedPlayer()) return;
		SendAIEvent(Result.IsSuccess() ? TerEnemyNativeGameplayTags::Enemy_ReturnHomeFinished : TerEnemyNativeGameplayTags::Enemy_ReturnHomeFailed);
		return;
	}
	
	HandleCombatMoveCompleted(RequestID, Result);
}

// 플레이어 감지 확인
bool ATerWalkerAIController::TryReacquirePerceivedPlayer()
{
	const UAbilitySystemComponent* EnemyASC = IsValid(ControlledEnemy) ? ControlledEnemy->GetAbilitySystemComponent() : nullptr;
	if (EnemyASC && EnemyASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return false;
	}

	if (!HasAuthority() || !IsValid(ControlledEnemy) || !IsValid(AIPerception)
		|| !ControlledEnemy->CombatComponent || ControlledEnemy->CombatComponent->IsDead()) return false;
	if (IsValid(TargetPlayer)) return true;

	TArray<AActor*> PerceivedActors;
	AIPerception->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(), PerceivedActors);
	for (AActor* Actor : PerceivedActors)
	{
		ATerCharacter* Player = Cast<ATerCharacter>(Actor);
		if (!IsValid(Player) || !ControlledEnemy->IsTargetWithinSightHeight(Player)) continue;
		const UAbilitySystemComponent* PlayerASC = Player->GetAbilitySystemComponent();
		if (!PlayerASC || PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)) continue;

		UTerWalkerSquadSubsystem::JoinSquad(ControlledEnemy, Player);
		if (TargetPlayer == Player) return true;
	}

	return false;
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

	if (UAbilitySystemComponent* ASC = ControlledEnemy->GetAbilitySystemComponent())
	{
		if (ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
		{
			return;
		}

		if (ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
		{
			SpawnAppearanceAbilitySystem = ASC;
			SpawnAppearanceHandle = ASC->RegisterGameplayTagEvent(
				TerCombatGameplayTags::State_Appearing, EGameplayTagEventType::NewOrRemoved)
				.AddUObject(this, &ThisClass::HandleSpawnAppearanceChanged);
			return;
		}
	}

	StateTreeAIComponent->StartLogic();
}

void ATerWalkerAIController::HandleSpawnAppearanceChanged(const FGameplayTag Tag, int32 Count)
{
	if (Count == 0 && !DeferredStateTreeStart.IsValid())
	{
		DeferredStateTreeStart = GetWorldTimerManager().SetTimerForNextTick(
			FTimerDelegate::CreateUObject(this, &ThisClass::StartStateTreeAfterAppearance));
	}
}

void ATerWalkerAIController::StartStateTreeAfterAppearance()
{
	DeferredStateTreeStart.Invalidate();
	UAbilitySystemComponent* ASC = SpawnAppearanceAbilitySystem.Get();
	if (!ASC || !IsValid(ControlledEnemy) || GetPawn() != ControlledEnemy.Get() ||
		ControlledEnemy->GetAbilitySystemComponent() != ASC ||
		ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		ClearSpawnAppearanceSubscription();
		return;
	}

	if (ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return;
	}

	ClearSpawnAppearanceSubscription();
	if (IsValid(StateTreeAIComponent))
	{
		StateTreeAIComponent->StartLogic();
	}
}

void ATerWalkerAIController::ClearSpawnAppearanceSubscription()
{
	GetWorldTimerManager().ClearTimer(DeferredStateTreeStart);
	if (UAbilitySystemComponent* ASC = SpawnAppearanceAbilitySystem.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Appearing, EGameplayTagEventType::NewOrRemoved)
			.Remove(SpawnAppearanceHandle);
	}

	SpawnAppearanceHandle.Reset();
	SpawnAppearanceAbilitySystem.Reset();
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
	ClearSpawnAppearanceSubscription();
	if (IsValid(StateTreeAIComponent)) StateTreeAIComponent->StopLogic(TEXT("Unpossess"));
	PlayerAttackListener.Unregister();
	ClearPlayerDeathSubscription();
	CancelCombatMovement();
	GetWorld()->GetTimerManager().ClearTimer(CheckPlayerInZOffsetTimerHandle);
	GetWorld()->GetTimerManager().ClearTimer(PlayerDeathReturnHomeTimerHandle);
	ClearCombatDelegates();
	if (IsValid(AIPerception))
	{
		AIPerception->OnTargetPerceptionUpdated.RemoveDynamic(this, &ThisClass::OnTargetPerceptionUpdated);
		AIPerception->SetSenseEnabled(UAISense_Sight::StaticClass(), false);
		AIPerception->ForgetAll();
	}
	ClearFocus(EAIFocusPriority::Gameplay);
	SetActorTickEnabled(false);
	ClearTargetPlayer();
	ControlledEnemy = nullptr;
}

void ATerWalkerAIController::ClearTargetPlayer()
{
	AActor* PreviousEnemy = ControlledEnemy.Get();
	AActor* PreviousTargetPlayer = IsValid(TargetPlayer) ? TargetPlayer.Get() : nullptr;

	if (IsValid(ControlledEnemy))
	{
		ControlledEnemy->TargetPlayer = nullptr;
	}
	TargetPlayer = nullptr;
	UTerWalkerSquadSubsystem::LeaveSquad(ControlledEnemy);

	if (PreviousTargetPlayer && UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerEnemyPlayerLostMessage Message;
		Message.Instigator = PreviousEnemy;
		Message.TargetPlayer = PreviousTargetPlayer;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCombatGameplayTags::Event_PlayerLost, Message);
	}
}

void ATerWalkerAIController::BroadcastPlayerLost()
{
	if (!IsValid(ControlledEnemy)) return;
	SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ReturnHomeRequested);
}

void ATerWalkerAIController::OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	const UAbilitySystemComponent* EnemyASC = IsValid(ControlledEnemy) ? ControlledEnemy->GetAbilitySystemComponent() : nullptr;
	if (EnemyASC && EnemyASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return;
	}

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
	
	UTerWalkerSquadSubsystem::JoinSquad(ControlledEnemy, Player);
}

// 플레이어가 근거리에서 공격 시 회피율에 따라 Dodge
void ATerWalkerAIController::HandlePlayerAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message)
{
	const UAbilitySystemComponent* EnemyASC = IsValid(ControlledEnemy) ? ControlledEnemy->GetAbilitySystemComponent() : nullptr;
	if (EnemyASC && EnemyASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return;
	}

	if (!IsValid(TargetPlayer) || !IsValid(ControlledEnemy)) return;
	if (!ControlledEnemy->CanDodge()) return;
	if ((TargetPlayer->GetActorLocation() - ControlledEnemy->GetActorLocation()).Size2D() <= ControlledEnemy->MinAvoidanceDistance)
	{
		if (FMath::RandRange(0.f, 1.f) <= ControlledEnemy->AvoidanceProbability)
		{
			ControlledEnemy->RequestDodge();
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
	ReturnHomeRequestID = FAIRequestID::InvalidRequest;
	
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
	
	ControlledEnemy->CancelCombatAbilities();
	
	const EPathFollowingRequestResult::Type Result = MoveToLocation(ControlledEnemy->HomeLocation, 20.f, false, true, true, true);
	
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		ReturnHomeRequestID = GetCurrentMoveRequestID();
	}
	
	ClearFocus(EAIFocusPriority::Gameplay);
	SetActorTickEnabled(false);
	PlayerAttackListener.Unregister();
	ClearPlayerDeathSubscription();
	ClearTargetPlayer();
	
	UCharacterMovementComponent* CM = ControlledEnemy->GetCharacterMovement();
	CM->bUseControllerDesiredRotation = false;
	CM->bOrientRotationToMovement = true;
	CM->MaxWalkSpeed = ControlledEnemy->DefaultWalkSpeed;
	GetWorld()->GetTimerManager().ClearTimer(CheckPlayerInZOffsetTimerHandle);

	if (Result == EPathFollowingRequestResult::Failed)
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ReturnHomeFailed);
	}
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal && !TryReacquirePerceivedPlayer())
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ReturnHomeFinished);
	}

	return true;
}

// 사망 시 정리
void ATerWalkerAIController::HandleWalkerDeath()
{
	// 높이 검사, 예약된 플레이어 사망 후 복귀 중단.
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(CheckPlayerInZOffsetTimerHandle);
	TimerManager.ClearTimer(PlayerDeathReturnHomeTimerHandle);
	
	ClearCombatDelegates();
	CancelCombatMovement();
	PlayerAttackListener.Unregister();

	// 시체가 군중 회피 대상으로 남아 살아 있는 Walker의 이동을 막지 않게 한다. 이동을 멈춘(Idle) 뒤에만 해제된다.
	if (UCrowdFollowingComponent* CrowdFollowing = Cast<UCrowdFollowingComponent>(GetPathFollowingComponent()))
	{
		CrowdFollowing->SetCrowdSimulationState(ECrowdSimulationState::Disabled);
	}

	ClearPlayerDeathSubscription();

	ClearFocus(EAIFocusPriority::Gameplay);
	SetActorTickEnabled(false);
	ClearTargetPlayer();
	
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

void ATerWalkerAIController::ClearCombatTarget()
{
	GetWorld()->GetTimerManager().ClearTimer(PlayerDeathReturnHomeTimerHandle);
	ClearFocus(EAIFocusPriority::Gameplay);
	SetActorTickEnabled(false);
	PlayerAttackListener.Unregister();
	ClearPlayerDeathSubscription();
	ClearTargetPlayer();
}

void ATerWalkerAIController::HandleCombatMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
}

void ATerWalkerAIController::ClearCombatDelegates()
{
}
