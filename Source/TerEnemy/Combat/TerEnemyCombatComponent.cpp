#include "TerEnemyCombatComponent.h"

#include "Character/TerCharacter.h"
#include "Character/TerWalkerCharacter.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Common/TerWalkerSquadSubsystem.h"

// 피격 시 스쿼드에 플레이어 발각 알림
void UTerEnemyCombatComponent::HandleDamageResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution)
{
	UAbilitySystemComponent* SourceASC = EffectContext.GetOriginalInstigatorAbilitySystemComponent();
	ATerCharacter* Player = SourceASC ? Cast<ATerCharacter>(SourceASC->GetAvatarActor()) : nullptr;
	
	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(GetOwner());
	if (!IsValid(Enemy)) return;
	
	if (UTerWalkerSquadSubsystem* SquadSubsystem = GetWorld()->GetSubsystem<UTerWalkerSquadSubsystem>())
	{
		SquadSubsystem->ReportPlayerDetected(Enemy, Player);
	}
	
	Super::HandleDamageResolved(EffectContext, CombatHitData, Resolution);
}

// 플레이어의 약/강 공격에 따른 리액션 선택.
FTerCombatReactionResult UTerEnemyCombatComponent::ResolveHitReaction(const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) const
{
	const ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(GetOwner());
	if (!Enemy) return ETerCombatReaction::None;
	
	// 적이 강공격 중 Poise가 있으면 공격을 계속한다.
	//if (Enemy->IsStrongAttackActive() && !Resolution.bPoiseBroken) return ETerCombatReaction::None;

	return CombatHitData.AttackType == ETerAttackType::Weak ? ETerCombatReaction::HitWeak : ETerCombatReaction::HitStrong;
}

// Enemy 무기 든 상태 / 들지 않은 상태
UAnimMontage* UTerEnemyCombatComponent::ResolveReactionMontage(const FTerCombatReactionResult& Result, const FVector& AttackDirection) const
{
	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(GetOwner());
	const FTerCombatReactionMontages* Montages = ReactionMontages.Find(Result.Reaction);
	if (!Enemy->bDrawn)
	{
		Montages = DrawnFalseReactionMontageMap.Find(Result.Reaction);
	}
	
	return Montages->Resolve(Enemy, AttackDirection);
}
