#include "TerEnemyCombatComponent.h"

#include "Character/TerCharacter.h"
#include "Character/TerWalkerCharacter.h"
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

// Enemy 무기 든 상태 / 들지 않은 상태
UAnimMontage* UTerEnemyCombatComponent::ResolveReactionMontage(const FTerCombatReactionResult& Result, const FVector& AttackDirection) const
{
	const ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(GetOwner());
	if (!IsValid(Enemy)) return nullptr;
	if (Enemy->bDrawn) return Super::ResolveReactionMontage(Result, AttackDirection);
	if (Result.Reaction == ETerCombatReaction::PoiseBroken)
	{
		return ResolveStageReactionMontage(DrawnFalseReactionStageMontages, Result.ReactionStage, AttackDirection);
	}
	const FTerCombatReactionMontages* Montages = DrawnFalseReactionMontageMap.Find(Result.Reaction);
	return Montages ? Montages->Resolve(Enemy, AttackDirection) : nullptr;
}
