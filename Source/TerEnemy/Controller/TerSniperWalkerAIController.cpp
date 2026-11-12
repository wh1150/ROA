#include "TerSniperWalkerAIController.h"
#include "AbilitySystemComponent.h"
#include "Character/TerCharacter.h"
#include "Character/TerSniperRifleWalkerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Common/TerWalkerSquadSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Sight.h"
#include "TimerManager.h"

ATerSniperWalkerAIController::ATerSniperWalkerAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

ATerSniperRifleWalkerCharacter* ATerSniperWalkerAIController::GetSniperEnemy() const
{
	return Cast<ATerSniperRifleWalkerCharacter>(ControlledEnemy);
}

void ATerSniperWalkerAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (!IsValid(GetSniperEnemy())) return;

	// 시야각·시야선 없이 거리만으로 감지하므로 시야 감지는 끈다.
	if (IsValid(AIPerception)) AIPerception->SetSenseEnabled(UAISense_Sight::StaticClass(), false);

	FTimerManagerTimerParameters TimerParameters;
	TimerParameters.bLoop = true;
	TimerParameters.bMaxOncePerFrame = true;
	GetWorld()->GetTimerManager().SetTimer(SensingTimerHandle, this, &ThisClass::UpdatePlayerSensing, 0.1f, TimerParameters);
}

void ATerSniperWalkerAIController::ClearCombatDelegates()
{
	Super::ClearCombatDelegates();
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(SensingTimerHandle);
}

void ATerSniperWalkerAIController::ReleaseCombatTarget()
{
	ClearCombatTarget();
}

// 감지 범위 안의 가장 가까운 생존 플레이어
ATerCharacter* ATerSniperWalkerAIController::FindPlayerInDetectRange() const
{
	const ATerSniperRifleWalkerCharacter* Enemy = GetSniperEnemy();
	if (!IsValid(Enemy)) return nullptr;

	ATerCharacter* Nearest = nullptr;
	double NearestDistSq = FMath::Square(Enemy->DetectRadius);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PlayerController = It->Get();
		ATerCharacter* Player = PlayerController ? Cast<ATerCharacter>(PlayerController->GetPawn()) : nullptr;
		if (!IsValid(Player)) continue;
		const UAbilitySystemComponent* PlayerASC = Player->GetAbilitySystemComponent();
		if (!PlayerASC || PlayerASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)) continue;

		const double DistSq = FVector::DistSquared(Enemy->GetActorLocation(), Player->GetActorLocation());
		if (DistSq > NearestDistSq) continue;
		NearestDistSq = DistSq;
		Nearest = Player;
	}
	return Nearest;
}

void ATerSniperWalkerAIController::UpdatePlayerSensing()
{
	ATerSniperRifleWalkerCharacter* Enemy = GetSniperEnemy();
	if (!IsValid(Enemy) || Enemy->CombatComponent->IsDead()) return;

	const double Now = GetWorld()->GetTimeSeconds();
	if (ATerCharacter* Player = FindPlayerInDetectRange())
	{
		LastSensedTime = Now;
		if (TargetPlayer != Player)
		{
			// 스쿼드에 속하지 않으므로 자신만 교전하고 감지 메시지를 알린다.
			if (UTerWalkerSquadSubsystem* SquadSubsystem = GetWorld()->GetSubsystem<UTerWalkerSquadSubsystem>())
			{
				SquadSubsystem->ReportPlayerDetected(Enemy, Player);
			}
			else
			{
				Enemy->OnSquadEngaged(Player);
			}
		}
	}
	else if (IsValid(TargetPlayer) && Now - LastSensedTime >= Enemy->LoseTargetDelay && !Enemy->IsAttackActive())
	{
		// 범위를 벗어난 채 대기 시간이 지나면 감지를 푼다. 발견 상태(공격 GA)는 GA 가 스스로 대기 후 끝낸다.
		ReleaseCombatTarget();
		return;
	}

	// 미발견 상태에서만 사선을 확인한다. 발견 상태에서는 공격 GA 가 매 틱 확인한다.
	if (IsValid(TargetPlayer) && !Enemy->bPlayerDead && !Enemy->IsAttackActive()
		&& !Enemy->CombatComponent->IsReacting() && Enemy->CanSeeTarget())
	{
		SendAIEvent(TerEnemyNativeGameplayTags::Enemy_TargetSpotted);
	}
}
