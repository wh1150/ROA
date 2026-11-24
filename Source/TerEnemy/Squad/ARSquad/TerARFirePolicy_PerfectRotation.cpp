#include "TerARFirePolicy_PerfectRotation.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "TerARSquadTypes.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"
#include "Squad/TerWalkerSquadConfig.h"
#include "TerARSquadSubsystem.h"
#include "Ability/TerGA_AssaultRifleWalkerAttack.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Controller/TerAssaultRifleWalkerAIController.h"
#include "Character/TerCharacter.h"

namespace TerARPerfectRotation
{
	// 사격권을 받은 개체가 공격을 새로 시작하는 경우의 Strafe 상한. 기본 Strafe(5~7초)를 기다리지 않고 바로 사격하게 한다.
	constexpr float GrantedStrafeDuration = 0.5f;
}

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
	InOutOrder.MaxStrafeDuration = TerARPerfectRotation::GrantedStrafeDuration;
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

	// 순서상 앞이어도 지금 쏠 수 없는 개체는 건너뛰고, 준비된 개체를 맨 앞으로 당긴다. 건너뛴 개체는 그 뒤에 남아 다음 차례를 먼저 받는다.
	const int32 ReadyIndex = FindReadyIndex();
	if (ReadyIndex > 0)
	{
		TObjectPtr<ATerAssaultRifleWalkerCharacter> Ready = AttackTokenOrder[ReadyIndex];
		AttackTokenOrder.RemoveAt(ReadyIndex);
		AttackTokenOrder.Insert(Ready, 0);
	}

	// 사격 지시를 받으면 FillFireOrder에서 이 타이머가 지워진다.
	GetWorld()->GetTimerManager().SetTimer(OnAttackTimeOverHandle, this, &ThisClass::OnAttackTimeOver, AttackTimeLimit, false);

	UTerGA_AssaultRifleWalkerAttack* GA = AttackTokenOrder[0]->GetActiveAssaultRifleAttackGA();
	// 사격권 없이 Strafe 중이면 공격을 다시 시작하지 않고 그 자리에서 바로 사격으로 바꾼다.
	if (GA && GA->GrantFireOrderNow()) return;
	// 진행 중인 None 공격을 끝내 StateTree가 다시 공격 요청하게 한다
	if (GA) GA->AbortAttackGA(true);
}

int32 UTerARFirePolicy_PerfectRotation::FindReadyIndex() const
{
	int32 VisibleIndex = INDEX_NONE;
	for (int32 Index = 0; Index < AttackTokenOrder.Num(); ++Index)
	{
		ATerAssaultRifleWalkerCharacter* Walker = AttackTokenOrder[Index];
		if (!IsValid(Walker) || !Walker->CombatComponent || Walker->CombatComponent->IsDead() || Walker->CombatComponent->IsReacting()) continue;

		const ATerAssaultRifleWalkerAIController* Controller = Cast<ATerAssaultRifleWalkerAIController>(Walker->AIController);
		FVector SightOrigin;
		FVector AimLocation;
		if (!IsValid(Controller) || !IsValid(Walker->TargetPlayer) || !Walker->GetSightOrigin(SightOrigin) || !Walker->GetPlayerAimLocation(AimLocation)
			|| Controller->IsAimBlockedByWorld(SightOrigin, AimLocation, *Walker, *Walker->TargetPlayer)) continue;

		const UTerGA_AssaultRifleWalkerAttack* GA = Walker->GetActiveAssaultRifleAttackGA();
		if (GA && GA->CanGrantFireOrderNow()) return Index;
		if (VisibleIndex == INDEX_NONE) VisibleIndex = Index;
	}
	return VisibleIndex;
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
