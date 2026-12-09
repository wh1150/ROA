#include "TerWalkerAIController.h"
#include "Common/TerWalkerOptimization.h"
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
#include "Components/SkeletalMeshComponent.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerAttackMessage.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Navigation/CrowdFollowingComponent.h"
#include "Combat/Message/TerEnemyPlayerLostMessage.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TimerManager.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Hearing.h"
#include "NavigationSystem.h"
#include "Squad/Patrol/TerWalkerPatrolZone.h"
#include "Kismet/GameplayStatics.h"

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
	SightConfig->PeripheralVisionAngleDegrees = 60.f;
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = false;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = false;
	SightConfig->AutoSuccessRangeFromLastSeenLocation = -1.f;
	
	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
	HearingConfig->HearingRange = NoiseAwarenessRadius;
	// 청각은 GetTeamAttitudeTowards 가 아니라 팀 ID 로 거른다. 팀 ID 를 쓰지 않으므로 모두 받고 콜백에서 플레이어만 고른다.
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;
	// 0 이면 자극이 만료되지 않는다. 대시·점프 순간만 쓰므로 짧게.
	HearingConfig->SetMaxAge(1.f);
	
	AIPerception->ConfigureSense(*SightConfig);
	AIPerception->ConfigureSense(*HearingConfig);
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
	SetIdleMovementPaused(false);   // 멀리서 멈춰 있던 순찰 멤버가 인식 즉시 움직이도록
	if (IsValid(ControlledEnemy))
	{
		// 복귀 중 피격으로 다시 교전하면 이전 발견 위치를 유지한다.
		if (!bReturningHome || !bHasEngageOrigin)
		{
			EngageOrigin = ControlledEnemy->GetActorLocation();
			bHasEngageOrigin = true;
		}
		if (ControlledEnemy->MaxEngageDistance > 0.f)
		{
			GetWorldTimerManager().SetTimer(EngageLeashTimerHandle, this, &ThisClass::CheckEngageLeash, 0.25f, true);
		}
		ControlledEnemy->bPlayerDead = false;
		ControlledEnemy->SetCombatAnimUpdate(true);
		if (UCharacterMovementComponent* CM = ControlledEnemy->GetCharacterMovement())
		{
			CM->bOrientRotationToMovement = false;
			CM->bUseControllerDesiredRotation = false;
		}
	}
	bReturningHome = false;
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
		bReturningHome = false;
		if (Result.IsSuccess() && TryReacquirePerceivedPlayer()) return;
		SendAIEvent(Result.IsSuccess() ? TerEnemyNativeGameplayTags::Enemy_ReturnHomeFinished : TerEnemyNativeGameplayTags::Enemy_ReturnHomeFailed);
		return;
	}

	if (IdleMoveRequestID.IsValid() && RequestID == IdleMoveRequestID)
	{
		// 순찰 액터가 새 목적지를 주며 이전 이동을 끊은 경우는 무시한다.
		if (Result.HasFlag(FPathFollowingResultFlags::NewRequest)) return;
		IdleMoveRequestID = FAIRequestID::InvalidRequest;
		if (bIdleMovementActive && bWandering && !bIdleMovementPaused) ScheduleWanderMove();
		return;
	}

	HandleCombatMoveCompleted(RequestID, Result);
}

// 플레이어 감지 확인. 복귀가 끝난 뒤(도착, Idle 진입 등)에 부른다.
bool ATerWalkerAIController::TryReacquirePerceivedPlayer()
{
	bReturningHome = false;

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
	if (IsValid(AIPerception) && IsValid(SightConfig) && IsValid(HearingConfig))
	{
		SightConfig->PeripheralVisionAngleDegrees = SightConeAngle * 0.5f;
		HearingConfig->HearingRange = NoiseAwarenessRadius;
		AIPerception->ConfigureSense(*SightConfig);
		AIPerception->ConfigureSense(*HearingConfig);
		AIPerception->RequestStimuliListenerUpdate();
	}
	
	Super::OnPossess(InPawn);
	
	if (!IsValid(InPawn)) return;
	if (!IsValid(StateTreeAIComponent)) return;
	if (IsValid(StateTreeAsset))
	{
		StateTreeAIComponent->SetStateTree(StateTreeAsset);
	}
	
	ControlledEnemy = Cast<ATerWalkerCharacter>(InPawn);
	if (!ControlledEnemy) return;
	// 런타임 스폰은 폰 BeginPlay 전(PostInitializeComponents)에 빙의되어 아래에서 StateTree 가 먼저 시작된다.
	// 첫 배회 목적지가 기본값(원점) HomeLocation 기준으로 잡히지 않게 여기서 먼저 채운다.
	if (!ControlledEnemy->HasActorBegunPlay())
	{
		ControlledEnemy->HomeLocation = ControlledEnemy->GetActorLocation();
		ControlledEnemy->HomeRotation = ControlledEnemy->GetActorRotation();
	}
	AIPerception->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &ThisClass::OnTargetPerceptionUpdated);
	AIPerception->SetSenseEnabled(UAISense_Sight::StaticClass(), true);
	AIPerception->SetSenseEnabled(UAISense_Hearing::StaticClass(), true);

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

bool ATerWalkerAIController::UsesIdleMovement() const
{
	if (!IsValid(ControlledEnemy) || !ControlledEnemy->SupportsIdleMovement()) return false;
	return ControlledEnemy->GetPatrolZone() || ControlledEnemy->WanderRadius > 0.f;
}

void ATerWalkerAIController::StartIdleMovement()
{
	if (bIdleMovementActive || !UsesIdleMovement()) return;
	bIdleMovementActive = true;

	// 군중 분리·회피는 뭉쳐 걷는 이웃 때문에 속도 방향을 계속 흔들어 몸이 떨린다. 평시 이동 동안은 군중 시뮬레이션에서 빠져
	// 일반 경로 이동을 하고, 다른 walker 에게는 장애물로만 보이게 한다. 상태 전환은 이동이 멈춰 있을 때만 된다.
	if (UCrowdFollowingComponent* CrowdFollowing = Cast<UCrowdFollowingComponent>(GetPathFollowingComponent()))
	{
		CrowdFollowing->SetCrowdSeparation(false);
		SwitchCrowdSimulation(ECrowdSimulationState::ObstacleOnly);
	}

	// 방향 전환을 부드럽게: 지면 마찰은 속력을 유지한 채 속도 방향이 새 방향으로 돌아가는 빠르기를 정한다.
	// 마찰을 낮추면 모서리를 둥글게 돌고, 몸 회전도 그에 맞춰 늦춘다. 끝나면 원래 값으로 되돌린다.
	UCharacterMovementComponent* CM = ControlledEnemy->GetCharacterMovement();
	SavedGroundFriction = CM->GroundFriction;
	SavedRotationRate = CM->RotationRate;
	CM->GroundFriction = ControlledEnemy->IdleTurnFriction;
	CM->RotationRate = FRotator(0.f, ControlledEnemy->IdleTurnRate, 0.f);

	// 스플라인 순찰은 액터가 다음 갱신에서 목적지를 준다.
	const ATerWalkerPatrolZone* Zone = ControlledEnemy->GetPatrolZone();
	bWandering = !Zone || !Zone->DrivesMemberMovement();
	if (!bWandering) return;

	// 순찰 스쿼드에 없는 개체는 스스로 플레이어와의 거리를 보고 멀면 멈춘다. 스쿼드 개체는 순찰 액터가 판단한다.
	if (!Zone && LoneSleepDistance > 0.f)
	{
		GetWorldTimerManager().SetTimer(LoneSleepCheckTimerHandle, this, &ThisClass::UpdateLoneSleep,
			0.5f, true, FMath::FRandRange(0.f, 0.5f));
	}

	// 배회 영역 밖(전투 뒤, 박스 밖)이면 바로 들어가고, 안이면 잠시 쉬었다가 움직인다.
	const FVector Location = ControlledEnemy->GetActorLocation();
	const bool bInArea = Zone ? Zone->IsInWanderArea(Location)
		: FVector::DistSquared2D(Location, ControlledEnemy->HomeLocation) <= FMath::Square(ControlledEnemy->WanderRadius);
	if (bInArea) ScheduleWanderMove();
	else RequestWanderMove();
}

void ATerWalkerAIController::StopIdleMovement()
{
	// 멈춘 채 Idle 을 나가거나 순찰 스쿼드에 합류해도 CMC 가 꺼진 채 남지 않게 먼저 푼다.
	GetWorldTimerManager().ClearTimer(LoneSleepCheckTimerHandle);
	SetIdleMovementPaused(false);
	if (!bIdleMovementActive) return;
	bIdleMovementActive = false;
	bWandering = false;
	GetWorldTimerManager().ClearTimer(WanderWaitTimerHandle);

	if (IdleMoveRequestID.IsValid())
	{
		const bool bIdleMoveRunning = GetCurrentMoveRequestID() == IdleMoveRequestID;
		IdleMoveRequestID = FAIRequestID::InvalidRequest;
		if (bIdleMoveRunning) StopMovement();
	}

	// 이동을 멈춘 뒤라야 군중 시뮬레이션으로 되돌릴 수 있다.
	if (UCrowdFollowingComponent* CrowdFollowing = Cast<UCrowdFollowingComponent>(GetPathFollowingComponent()))
	{
		CrowdFollowing->SetCrowdSeparation(true);
		SwitchCrowdSimulation(ECrowdSimulationState::Enabled);
	}
	if (IsValid(ControlledEnemy))
	{
		UCharacterMovementComponent* CM = ControlledEnemy->GetCharacterMovement();
		CM->MaxWalkSpeed = ControlledEnemy->DefaultWalkSpeed;
		CM->GroundFriction = SavedGroundFriction;
		CM->RotationRate = SavedRotationRate;
		// 평시 이동은 이동 방향으로 몸을 돌린다. 전투 이동(근접 Strafe·Chase·BackStep 등)은 생성자 기본값(둘 다 false)을 전제로
		// bUseControllerDesiredRotation 만 켜므로, orient 가 남아 있으면 그쪽이 우선해 플레이어 대신 이동 방향을 본다.
		CM->bOrientRotationToMovement = false;
		CM->bUseControllerDesiredRotation = false;
	}
}

// 군중 관리자는 등록할 때만 시뮬레이션 대상 여부를 정한다. 등록된 채로 Enabled ↔ ObstacleOnly 를 바꾸면 반영되지 않아,
// ObstacleOnly 로 등록된 개체는 Enabled 로 돌아와도 Detour 가 움직이지 않는다(이동 명령을 받고도 제자리). Disabled 를 거쳐 다시 등록한다.
void ATerWalkerAIController::SwitchCrowdSimulation(const ECrowdSimulationState NewState)
{
	UCrowdFollowingComponent* CrowdFollowing = Cast<UCrowdFollowingComponent>(GetPathFollowingComponent());
	if (!CrowdFollowing || CrowdFollowing->GetCrowdSimulationState() == NewState) return;

	if (CrowdFollowing->GetCrowdSimulationState() == ECrowdSimulationState::Disabled)
	{
		CrowdFollowing->SetCrowdSimulationState(ECrowdSimulationState::ObstacleOnly);
	}
	CrowdFollowing->SetCrowdSimulationState(ECrowdSimulationState::Disabled);
	CrowdFollowing->SetCrowdSimulationState(NewState);
}

bool ATerWalkerAIController::RequestIdleMoveTo(const FVector& Goal, const float Speed, const bool bStopOnFinish)
{
	// 플레이어를 발견한 뒤 Idle 을 나가기 전(한 틱 사이)에 배회 타이머 등이 불러도 전투 포커스를 지우지 않게 한다.
	if (!bIdleMovementActive || bIdleMovementPaused || !IsValid(ControlledEnemy) || IsValid(TargetPlayer)) return false;

	ApplyIdleMoveSettings(Speed);
	IdleMoveRequestID = FAIRequestID::InvalidRequest;
	const EPathFollowingRequestResult::Type Result = MoveToLocation(Goal, 30.f, false, true, true, false, nullptr, false);
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		IdleMoveRequestID = GetCurrentMoveRequestID();
		GetPathFollowingComponent()->SetStopMovementOnFinish(bStopOnFinish);
	}
	return Result != EPathFollowingRequestResult::Failed;
}

void ATerWalkerAIController::SetIdleMovementPaused(const bool bPaused)
{
	if (bIdleMovementPaused == bPaused) return;
	bIdleMovementPaused = bPaused;

	if (bPaused)
	{
		GetWorldTimerManager().ClearTimer(WanderWaitTimerHandle);
		if (IdleMoveRequestID.IsValid())
		{
			const bool bIdleMoveRunning = GetCurrentMoveRequestID() == IdleMoveRequestID;
			IdleMoveRequestID = FAIRequestID::InvalidRequest;   // OnMoveCompleted 가 다시 배회를 예약하지 않게 먼저 지운다
			if (bIdleMoveRunning) StopMovement();
		}
	}

	UCharacterMovementComponent* CM = IsValid(ControlledEnemy) ? ControlledEnemy->GetCharacterMovement() : nullptr;
	if (bPaused)
	{
		if (CM)
		{
			// 남은 속도·가속도로 AnimBP 가 제자리 걷기를 하지 않게 속도를 지우고, 가속도도 0 으로 갱신될 만큼 더 Tick 한 뒤 끈다.
			CM->StopMovementImmediately();
			GetWorldTimerManager().SetTimer(IdleSleepTickOffTimerHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				if (!bIdleMovementPaused || !IsValid(ControlledEnemy)) return;
				ControlledEnemy->GetCharacterMovement()->SetComponentTickEnabled(false);
				// 멀리서 멈춰 선 동안에는 포즈를 갱신하지 않는다. 화면 밖이어도 메시 틱 호출 자체에 비용이 든다.
				USkeletalMeshComponent* MeshComp = ControlledEnemy->GetMesh();
				if (TerWalkerOptimization::IsEnabled() && MeshComp && MeshComp->IsComponentTickEnabled())
				{
					MeshComp->SetComponentTickEnabled(false);
					bSleepMeshTickDisabled = true;
				}
			}), 0.2f, false);
		}
	}
	else
	{
		GetWorldTimerManager().ClearTimer(IdleSleepTickOffTimerHandle);
		if (CM) CM->SetComponentTickEnabled(true);
		if (bSleepMeshTickDisabled)
		{
			bSleepMeshTickDisabled = false;
			if (IsValid(ControlledEnemy) && ControlledEnemy->GetMesh()) ControlledEnemy->GetMesh()->SetComponentTickEnabled(true);
		}
	}

	// 각자 배회는 깨어날 때 다시 예약한다. 스플라인 순찰은 액터가 다음 갱신에서 다시 지휘한다.
	if (!bPaused && bIdleMovementActive && bWandering) ScheduleWanderMove();
}

void ATerWalkerAIController::UpdateLoneSleep()
{
	if (!bIdleMovementActive || !IsValid(ControlledEnemy) || ControlledEnemy->GetPatrolZone()) return;

	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	// 로직이 멈춘 동안은 외부(드롭십 투하 등)가 직접 이동시키므로 CMC 를 끄지 않는다.
	if (!IsValid(Player) || StateTreeAIComponent->IsPaused())
	{
		SetIdleMovementPaused(false);
		return;
	}
	const float Threshold = bIdleMovementPaused ? LoneWakeDistance : LoneSleepDistance;
	SetIdleMovementPaused(FVector::DistSquared(ControlledEnemy->GetActorLocation(), Player->GetActorLocation()) > FMath::Square(Threshold));
}

void ATerWalkerAIController::ApplyIdleMoveSettings(const float Speed)
{
	ClearFocus(EAIFocusPriority::Gameplay);
	UCharacterMovementComponent* CM = ControlledEnemy->GetCharacterMovement();
	CM->bUseControllerDesiredRotation = false;
	CM->bOrientRotationToMovement = true;
	CM->MaxWalkSpeed = Speed;
}

void ATerWalkerAIController::ScheduleWanderMove()
{
	const FVector2D Wait = ControlledEnemy->WanderWaitTime;
	const float Delay = FMath::FRandRange(FMath::Max(0.1f, Wait.X), FMath::Max(0.1f, Wait.Y));
	GetWorldTimerManager().SetTimer(WanderWaitTimerHandle, this, &ThisClass::RequestWanderMove, Delay, false);
}

void ATerWalkerAIController::RequestWanderMove()
{
	if (!bIdleMovementActive || bIdleMovementPaused || !bWandering || !IsValid(ControlledEnemy)) return;

	const ATerWalkerPatrolZone* Zone = ControlledEnemy->GetPatrolZone();
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const FVector Location = ControlledEnemy->GetActorLocation();
	constexpr float MinStep = 150.f;

	for (int32 Try = 0; Try < 6; ++Try)
	{
		FVector Goal;
		if (Zone)
		{
			if (!Zone->PickWanderPoint(Goal)) continue;
		}
		else
		{
			FNavLocation Point;
			if (!Navigation || !Navigation->GetRandomReachablePointInRadius(ControlledEnemy->HomeLocation, ControlledEnemy->WanderRadius, Point)) break;
			Goal = Point.Location;
		}
		if (FVector::DistSquared2D(Goal, Location) < FMath::Square(MinStep)) continue;
		if (RequestIdleMoveTo(Goal, ControlledEnemy->IdleWalkSpeed, true) && IdleMoveRequestID.IsValid()) return;
	}

	// 갈 곳을 못 찾으면 쉬었다가 다시 고른다.
	ScheduleWanderMove();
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

// 시야 밖에서 대시·점프한 플레이어. 기존 감지와 같은 경로(JoinSquad)로 교전을 시작한다.
void ATerWalkerAIController::HandleHeardPlayer(ATerCharacter* Player, const FAIStimulus& Stimulus)
{
	if (bReturningHome || IsValid(TargetPlayer) || !ControlledEnemy->IsTargetWithinSightHeight(Player)) return;
	const UAbilitySystemComponent* PlayerASC = Player->GetAbilitySystemComponent();
	if (!PlayerASC || PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)) return;
	if (bNoiseRequiresLineOfSight && IsNoiseBlockedByWorld(Stimulus.StimulusLocation, *Player)) return;

	UTerWalkerSquadSubsystem::JoinSquad(ControlledEnemy, Player);
}

// ATerCharacter::CanBeSeenFrom 과 같은 채널·판정으로 눈 → 소리 위치를 가리는지 본다.
bool ATerWalkerAIController::IsNoiseBlockedByWorld(const FVector& NoiseLocation, const ATerCharacter& Player) const
{
	FVector EyeLocation;
	FRotator EyeRotation;
	ControlledEnemy->GetActorEyesViewPoint(EyeLocation, EyeRotation);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerWalkerNoiseLoS), true, ControlledEnemy);
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, EyeLocation, NoiseLocation, GET_AI_CONFIG_VAR(DefaultSightCollisionChannel), QueryParams)) return false;
	const AActor* HitActor = Hit.GetActor();
	return !HitActor || !HitActor->IsOwnedBy(&Player);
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
	StopIdleMovement();
	SetIdleMovementPaused(false);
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
		AIPerception->SetSenseEnabled(UAISense_Hearing::StaticClass(), false);
		AIPerception->ForgetAll();
	}
	ClearFocus(EAIFocusPriority::Gameplay);
	SetActorTickEnabled(false);
	ClearTargetPlayer();
	bReturningHome = false;
	bHasEngageOrigin = false;
	ControlledEnemy = nullptr;
}

void ATerWalkerAIController::ClearTargetPlayer()
{
	AActor* PreviousEnemy = ControlledEnemy.Get();
	AActor* PreviousTargetPlayer = IsValid(TargetPlayer) ? TargetPlayer.Get() : nullptr;
	GetWorldTimerManager().ClearTimer(EngageLeashTimerHandle);

	if (IsValid(ControlledEnemy))
	{
		ControlledEnemy->TargetPlayer = nullptr;
		ControlledEnemy->SetCombatAnimUpdate(false);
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
	// 순찰 스쿼드는 전원이 함께 놓친다.
	if (ATerWalkerPatrolZone* Zone = ControlledEnemy->GetPatrolZone())
	{
		Zone->NotifyMemberLostPlayer(ControlledEnemy);
		return;
	}
	SendAIEvent(TerEnemyNativeGameplayTags::Enemy_ReturnHomeRequested);
}

bool ATerWalkerAIController::IsPatrolSquadTrackingPlayer() const
{
	const ATerWalkerPatrolZone* Zone = IsValid(ControlledEnemy) ? ControlledEnemy->GetPatrolZone() : nullptr;
	return Zone && IsValid(TargetPlayer) && Zone->IsSquadTrackingPlayer(ControlledEnemy, TargetPlayer);
}

bool ATerWalkerAIController::ShouldLosePlayer(const float Distance, const float LoseDistance) const
{
	return Distance > LoseDistance && !IsPatrolSquadTrackingPlayer();
}

// 발견 위치에서 너무 멀어지면 추격을 멈추고 복귀한다. 순찰 스쿼드는 한 명이라도 넘으면 전원 복귀한다.
// 상태에 따라 복귀 요청을 받지 못할 수 있어, 복귀가 타깃을 지울 때까지 반복해서 요청한다.
void ATerWalkerAIController::CheckEngageLeash()
{
	if (!IsValid(ControlledEnemy) || !IsValid(TargetPlayer) || !bHasEngageOrigin
		|| !ControlledEnemy->CombatComponent || ControlledEnemy->CombatComponent->IsDead())
	{
		GetWorldTimerManager().ClearTimer(EngageLeashTimerHandle);
		return;
	}
	if (FVector::DistSquared2D(ControlledEnemy->GetActorLocation(), EngageOrigin) <= FMath::Square(ControlledEnemy->MaxEngageDistance)) return;
	if (ControlledEnemy->ShouldDeferEngageLeash()) return;

	BroadcastPlayerLost();
}

void ATerWalkerAIController::OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	const UAbilitySystemComponent* EnemyASC = IsValid(ControlledEnemy) ? ControlledEnemy->GetAbilitySystemComponent() : nullptr;
	if (EnemyASC && EnemyASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Appearing))
	{
		return;
	}

	if (!IsValid(Actor) || !IsValid(ControlledEnemy) || !ControlledEnemy->CombatComponent || ControlledEnemy->CombatComponent->IsDead()) return;

	ATerCharacter* Player = Cast<ATerCharacter>(Actor);
	if (!Player) return;
	
	if (Stimulus.Type == UAISense::GetSenseID<UAISense_Hearing>())
	{
		// 대시·점프 순간에만 반응한다. 자극 만료(감지 상실)는 무시한다.
		if (Stimulus.WasSuccessfullySensed()) HandleHeardPlayer(Player, Stimulus);
		return;
	}
	if (Stimulus.Type != UAISense::GetSenseID<UAISense_Sight>()) return;
	
	// 플레이어와 높이 차로 감지 상실 시 복귀 요청
	if (!Stimulus.WasSuccessfullySensed())
	{
		if (Player == TargetPlayer && IsValid(ControlledEnemy) && !ControlledEnemy->IsTargetWithinSightHeight(Player)
			&& !IsPatrolSquadTrackingPlayer())
		{
			BroadcastPlayerLost();
		}
		return;
	}

	// 복귀 중에는 공격당하지 않는 한 복귀를 마친다.
	if (bReturningHome) return;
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

	// 플레이어를 발견한 위치로 돌아간 뒤 Idle 에서 순찰·배회를 재개한다(순찰 스쿼드는 스플라인이나 박스로, 혼자면 첫 지점 둘레로).
	// 발견 지점 이탈 복귀를 쓰지 않는 개체(저격)는 첫 지점으로 돌아간다.
	const bool bReturnToEngageOrigin = bHasEngageOrigin && ControlledEnemy->MaxEngageDistance > 0.f;
	const FVector ReturnLocation = bReturnToEngageOrigin ? EngageOrigin : ControlledEnemy->HomeLocation;
	const EPathFollowingRequestResult::Type Result = MoveToLocation(ReturnLocation, 20.f, false, true, true, true);

	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		ReturnHomeRequestID = GetCurrentMoveRequestID();
		bReturningHome = true;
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
	StopIdleMovement();
	CancelCombatMovement();
	PlayerAttackListener.Unregister();

	if (ATerWalkerPatrolZone* Zone = IsValid(ControlledEnemy) ? ControlledEnemy->GetPatrolZone() : nullptr)
	{
		Zone->HandleMemberGone(ControlledEnemy);
	}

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
		AIPerception->SetSenseEnabled(UAISense_Hearing::StaticClass(), false);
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
