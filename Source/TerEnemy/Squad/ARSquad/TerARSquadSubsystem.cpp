#include "TerARSquadSubsystem.h"
#include "Character/TerWalkerCharacter.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "SceneView.h"
#include "TimerManager.h"
#include "TerARSquadTypes.h"
#include "Squad/TerWalkerSquadConfig.h"
#include "TerARFirePolicy.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"

FTerARFireOrder UTerARSquadSubsystem::RequestFireOrder(const ATerAssaultRifleWalkerCharacter* Walker)
{
	RemoveInvalidMembers();
	
	FTerARFireOrder Order;
	if (!Policy)
	{
		// 정책 미지정 시 기본 일반 사격
		Order.FireType = ETerARFireType::Normal;
		Order.Accuracy = BaseAccuracy;
		return Order;
	}
	if (!Policy->CanStartFire(Walker)) return Order; // 사격 금지 → None 그대로 반환

	// 사격 종류와 명중률은 정책이 정한다.
	Policy->FillFireOrder(Walker, Order);
	Order.Accuracy = FMath::Clamp(Order.Accuracy, 0.f, 1.f);
	return Order;
}

void UTerARSquadSubsystem::ReportFireResult(ATerAssaultRifleWalkerCharacter* Walker, const FTerARFireResult& Result)
{
	if (Policy) Policy->OnFireFinished(Walker, Result);
}

bool UTerARSquadSubsystem::ResolveShot(ATerAssaultRifleWalkerCharacter* Walker, bool bRolledHit)
{
	return Policy ? Policy->ResolveShot(Walker, bRolledHit) : bRolledHit;
}

void UTerARSquadSubsystem::RevokeHit(ATerAssaultRifleWalkerCharacter* Walker)
{
	if (Policy) Policy->RevokeHit(Walker);
}

void UTerARSquadSubsystem::ReserveFlankDestination(const ATerAssaultRifleWalkerCharacter* Walker, const FVector& Destination)
{
	if (IsValid(Walker)) FlankDestinations.Add(Walker, Destination);
}

void UTerARSquadSubsystem::ClearFlankDestination(const ATerAssaultRifleWalkerCharacter* Walker)
{
	FlankDestinations.Remove(Walker);
}

void UTerARSquadSubsystem::GetOtherFlankDestinations(const ATerAssaultRifleWalkerCharacter* Walker, TArray<FVector>& OutDestinations) const
{
	OutDestinations.Reset();
	for (const TPair<TWeakObjectPtr<const ATerAssaultRifleWalkerCharacter>, FVector>& Pair : FlankDestinations)
	{
		if (Pair.Key.IsValid() && Pair.Key.Get() != Walker) OutDestinations.Add(Pair.Value);
	}
}

void UTerARSquadSubsystem::OnSquadBegin(ATerWalkerCharacter* FirstMember)
{
	const UTerWalkerSquadConfig* Config = GetSquadConfig();
	const UTerARFirePolicy* Template = IsValid(Config) ? Config->ARFirePolicy.Get() : nullptr;
	if (!Template) return;
	
	// 에셋의 템플릿은 공유 객체이므로 복제본 사용함.
	Policy = DuplicateObject<UTerARFirePolicy>(Template, this);
	Policy->Initialize(this);
}

void UTerARSquadSubsystem::OnSquadEnd()
{
	if (Policy) GetWorld()->GetTimerManager().ClearAllTimersForObject(Policy);
	Policy = nullptr;
	FlankDestinations.Reset();
}

bool UTerARSquadSubsystem::CanAccept(const ATerWalkerCharacter* Walker) const
{
	return Cast<ATerAssaultRifleWalkerCharacter>(Walker) != nullptr;
}

void UTerARSquadSubsystem::OnMemberAdded(ATerWalkerCharacter* Walker)
{
	if (Policy) Policy->OnMemberJoined(Cast<ATerAssaultRifleWalkerCharacter>(Walker));
	QueueReevaluate();
}

void UTerARSquadSubsystem::OnMemberRemoved(ATerWalkerCharacter* Walker)
{
	if (Policy) Policy->OnMemberLeft(Cast<ATerAssaultRifleWalkerCharacter>(Walker));
	FlankDestinations.Remove(Cast<ATerAssaultRifleWalkerCharacter>(Walker));
	QueueReevaluate();
}

void UTerARSquadSubsystem::Reevaluate()
{
	RemoveInvalidMembers();
	if (Policy) Policy->Reevaluate();
}
