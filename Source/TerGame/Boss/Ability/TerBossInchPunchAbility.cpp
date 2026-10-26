#include "Boss/Ability/TerBossInchPunchAbility.h"

#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

void UBossInchPunchAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bExploded = false;
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UBossInchPunchAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	if (EventData.EventTag != BossGameplayTags::Event_Explosion || bExploded || !IsActive()) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss || !Boss->HasAuthority() || Boss->IsDead() || Boss->IsStaggered()
		|| !Boss->GetMesh()->DoesSocketExist(ExplosionSocket)) { return; }
	bExploded = true;
	const FVector Origin = Boss->GetMesh()->GetSocketLocation(ExplosionSocket);
	if (ExplosionEffect && Boss->GetNetMode() != NM_DedicatedServer)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(Boss, ExplosionEffect, Origin,
			FRotator::ZeroRotator, FVector(ExplosionEffectScale));
	}

	TArray<FHitResult> Hits;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(BossInchPunchExplosion), false, Boss);
	Boss->GetWorld()->SweepMultiByProfile(Hits, Origin, Origin, FQuat::Identity,
		TEXT("EnemyAttack"), FCollisionShape::MakeSphere(ExplosionRadius), QueryParams);
	TSet<AActor*> HitActors;
	for (const FHitResult& Hit : Hits)
	{
		if (!IsActive() || Boss->IsDead() || Boss->IsStaggered()) { break; }
		AActor* Target = Hit.GetActor();
		if (!IsValid(Target) || Target == Boss || HitActors.Contains(Target)) { continue; }
		HitActors.Add(Target);
		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
		Params.Target = Target;
		Params.HitResult = Hit;
		Params.HitId = TEXT("InchPunchExplosion");
		Params.AttackDirection = Target->GetActorLocation() - Origin;
		Params.bCanBeGuarded = bExplosionCanBeGuarded;
		Params.FixedDamage = ExplosionDamage;
		Params.PoiseDamage = ExplosionPoiseDamage;
		Params.ReactionStage = ExplosionReactionStage;
		Params.AttackTag = ExplosionAttackTag;
		FTerCombatHitDispatcher::Dispatch(Params);
	}
}

