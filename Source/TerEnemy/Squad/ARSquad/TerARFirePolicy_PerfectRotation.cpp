#include "TerARFirePolicy_PerfectRotation.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "TerARSquadTypes.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"
#include "Squad/TerWalkerSquadConfig.h"
#include "TerARSquadSubsystem.h"
#include "Ability/TerGA_AssaultRifleWalkerAttack.h"

void UTerARFirePolicy_PerfectRotation::Initialize(UTerARSquadSubsystem* InSquad)
{
	Super::Initialize(InSquad);
	
	const UTerWalkerSquadConfig* Config = Squad->GetSquadConfig();
	if (!IsValid(Config)) return;
	
	MinRotationDelay = Config->MinRotationDelay;
	MaxRotationDelay = Config->MaxRotationDelay;
	AttackTimeLimit = Config->AttackTimeLimit;
}

bool UTerARFirePolicy_PerfectRotation::CanStartFire(const ATerAssaultRifleWalkerCharacter* Walker) const
{
	// 맨 앞이고, 대기 시간이 지났을 때만 사격권 부여
	return AttackTokenOrder.Num() > 0 && AttackTokenOrder[0] == Walker && GetWorld()->GetTimeSeconds() >= NextAttackAllowedTime;
}

void UTerARFirePolicy_PerfectRotation::OnMemberJoined(ATerAssaultRifleWalkerCharacter* Walker)
{
	if (!Walker) return;
	AttackTokenOrder.AddUnique(Walker);
	if (AttackTokenOrder.Num() == 1) ScheduleWake();
}

void UTerARFirePolicy_PerfectRotation::OnMemberLeft(ATerAssaultRifleWalkerCharacter* Walker)
{
	const bool bWasFront = !AttackTokenOrder.IsEmpty() && AttackTokenOrder[0] == Walker;
	AttackTokenOrder.RemoveAll([Walker](const TObjectPtr<ATerAssaultRifleWalkerCharacter>& W) { return W == Walker || !IsValid(W); });
	if (bWasFront)
	{
		GetWorld()->GetTimerManager().ClearTimer(OnAttackTimeOverHandle);
		ScheduleWake();
	}
}

// Walker의 요청에 대해 InOutOrder에 명중률, 사격 타입 지정
void UTerARFirePolicy_PerfectRotation::FillFireOrder(const ATerAssaultRifleWalkerCharacter* Walker, FTerARFireOrder& InOutOrder)
{
	InOutOrder.FireType = ETerARFireType::Focused;
	InOutOrder.Accuracy = 1.f;
	GetWorld()->GetTimerManager().ClearTimer(OnAttackTimeOverHandle);
	GetWorld()->GetTimerManager().ClearTimer(WakeHandle);
}

void UTerARFirePolicy_PerfectRotation::OnFireFinished(ATerAssaultRifleWalkerCharacter* Walker, const FTerARFireResult& Result)
{
	if (AttackTokenOrder.IsEmpty() || AttackTokenOrder[0] != Walker 
		|| Result.FireType == ETerARFireType::None) return;
	
	RotateAndScheduleWake(Result.bCompleted ? FMath::FRandRange(MinRotationDelay, MaxRotationDelay) : 0.f);
}

// 배열 회전과 다음 개체 깨우기
void UTerARFirePolicy_PerfectRotation::RotateAndScheduleWake(float Delay)
{
	FTimerManager& TM = GetWorld()->GetTimerManager();
	TM.ClearTimer(OnAttackTimeOverHandle);
	
	ATerAssaultRifleWalkerCharacter* Front = AttackTokenOrder[0];
	AttackTokenOrder.RemoveAt(0);
	AttackTokenOrder.Add(Front);
	NextAttackAllowedTime = GetWorld()->GetTimeSeconds() + Delay;
	
	ScheduleWake();
}

// 배열 가장 앞의 개체를 깨운다.
void UTerARFirePolicy_PerfectRotation::WakeFront()
{
	if (AttackTokenOrder.IsEmpty()) return;
	// 진행 중인 None 공격을 끝내 StateTree가 다시 공격 요청하게 한다
	if (UTerGA_AssaultRifleWalkerAttack* GA = AttackTokenOrder[0]->GetActiveAssaultRifleAttackGA()) GA->AbortAttackGA(true);
	GetWorld()->GetTimerManager().SetTimer(OnAttackTimeOverHandle, this, &ThisClass::OnAttackTimeOver, AttackTimeLimit, false);
}

// 제한 시간 내 공격 못한 경우 실패 처리.
void UTerARFirePolicy_PerfectRotation::OnAttackTimeOver()
{
	if (!AttackTokenOrder.IsEmpty()) RotateAndScheduleWake(0.f);
}

// 남은 대기 시간에 따라 WakeFront 호출
void UTerARFirePolicy_PerfectRotation::ScheduleWake()
{
	FTimerManager& TM = GetWorld()->GetTimerManager();
	const double Remaining = NextAttackAllowedTime - GetWorld()->GetTimeSeconds();
	if (Remaining > 0.0) TM.SetTimer(WakeHandle, this, &ThisClass::WakeFront, static_cast<float>(Remaining), false);
	else WakeHandle = TM.SetTimerForNextTick(this, &ThisClass::WakeFront);
}
