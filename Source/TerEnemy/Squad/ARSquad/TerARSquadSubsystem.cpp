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
	Order.Accuracy = BaseAccuracy;
	if (Policy) Policy->FillFireOrder(Walker, Order);

	if (Order.bPerfectDesignated)
	{
		Order.FireType = ETerARFireType::Perfect;
		Order.Accuracy = 1.f;
	}
	else
	{
		Order.Accuracy = FMath::Clamp(Order.Accuracy, 0.f, 1.f);
		Order.FireType = Order.Accuracy >= FocusedAccuracyThreshold ? ETerARFireType::Focused : ETerARFireType::Normal;
	}
	return Order;
}

void UTerARSquadSubsystem::ReportFireResult(ATerAssaultRifleWalkerCharacter* Walker, const FTerARFireResult& Result)
{
	if (Policy) Policy->OnFireFinished(Walker, Result);
}

bool UTerARSquadSubsystem::CanStartFire(const ATerAssaultRifleWalkerCharacter* Walker) const
{
	if (Policy) return Policy->CanStartFire(Walker);
	return true;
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
	QueueReevaluate();
}

void UTerARSquadSubsystem::Reevaluate()
{
	RemoveInvalidMembers();
	if (Policy) Policy->Reevaluate();
}
