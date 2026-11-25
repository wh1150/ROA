#include "Common/TerSilkTrapAttackGroup.h"

#include "Character/SilkTrap/TerSilkTrapSpider.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

UWorld* UTerSilkTrapAttackGroup::GetWorld() const
{
	return !IsTemplate() && GetOuter() ? GetOuter()->GetWorld() : nullptr;
}

APawn* UTerSilkTrapAttackGroup::GetTarget() const { return Target.Get(); }
void UTerSilkTrapAttackGroup::SetTarget(APawn* InTarget) { Target = InTarget; }

bool UTerSilkTrapAttackGroup::TryBeginAttack(ATerSilkTrapSpider* Spider)
{
	if (!IsValid(Spider) || Attacker.IsValid() || !GetWorld()
		|| GetWorld()->GetTimeSeconds() < NextAttackTime) return false;
	Attacker = Spider;
	return true;
}

void UTerSilkTrapAttackGroup::FinishAttack(ATerSilkTrapSpider* Spider)
{
	if (Attacker.Get() != Spider) return;
	Attacker.Reset();
	if (GetWorld()) NextAttackTime = GetWorld()->GetTimeSeconds() + FMath::Max(SharedAttackCooldown, 0.0f);
}
