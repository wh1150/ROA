#include "Character/SilkTrap/TerSilkTrapSpider.h"

#include "Animation/AnimSequence.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

ATerSilkTrapSpider::ATerSilkTrapSpider(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ExplosionHitId = TEXT("SilkTrapSpiderParry");
	// 거미는 패링당해 터질 때만 플레이어에게 폭발 피해를 준다. 스파이더마인의 절반쯤이고, HP 감소가 자연수로 떨어지게 맞췄다.
	// 실드 가득: 36.666664 → HP -11 / 실드 일부: 66.666664 → HP -20 / 실드 없음: 30 → HP -30
	// (HP 몫 = 데미지 × (1 - 0.7)이 float로 정확히 정수가 되는 값이다.)
	FullShieldExplosionDamage = 36.666664f;
	PartialShieldExplosionDamage = 66.666664f;
	NoShieldExplosionDamage = 30.0f;
}

void ATerSilkTrapSpider::BeginPlay()
{
	Super::BeginPlay();
	SetBlocksCharacters(true);
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
}

void ATerSilkTrapSpider::TickTrap(const float DeltaSeconds, APawn* Player)
{
	if (!Player || bDying) return;
	const FVector PlayerLocation = Player->GetActorLocation();
	const float Distance = FVector::Dist(PlayerLocation, GetActorLocation());

	if (GetTrapState() != ETerSilkTrapState::Active) return;

	if (bAttacking)
	{
		FaceTowards(PlayerLocation, DeltaSeconds, 6.0f);
		return;
	}
	if (Distance > AggroRadius)
	{
		PlayAnim(IdleAnim, true);
		return;
	}
	if (Distance > AttackRange)
	{
		AddMovementInput((PlayerLocation - GetActorLocation()).GetSafeNormal2D());
		PlayAnim(MoveAnim, true);
		return;
	}

	FaceTowards(PlayerLocation, DeltaSeconds, 10.0f);
	if (GetWorld()->GetTimeSeconds() >= NextAttackTime) StartAttack();
	else PlayAnim(IdleAnim, true);
}

void ATerSilkTrapSpider::StartAttack()
{
	if (AttackAnims.IsEmpty()) return;
	UAnimSequence* Anim = AttackAnims[FMath::RandHelper(AttackAnims.Num())];
	if (!Anim) return;

	bAttacking = true;
	GetCharacterMovement()->StopMovementImmediately();

	// 판정까지의 선딜레이는 공격마다 같게 맞춘다: 가장 늦게 판정하는 공격(양손)에 맞춰 빠른 공격(한손)은 판정 전까지 느리게 재생한다.
	const float Length = Anim->GetPlayLength();
	const float HitAnimTime = Length * AttackHitTimeRatio;
	float HitTime = FMath::Max(HitAnimTime, 0.01f);
	for (const UAnimSequence* Other : AttackAnims)
	{
		if (Other) HitTime = FMath::Max(HitTime, Other->GetPlayLength() * AttackHitTimeRatio);
	}
	PlayAnim(Anim, false, HitAnimTime > 0.0f ? HitAnimTime / HitTime : 1.0f);
	GetWorldTimerManager().SetTimer(AttackHitTimer, this, &ThisClass::AttackHitCheck, HitTime, false);
	GetWorldTimerManager().SetTimer(AttackEndTimer, this, &ThisClass::EndAttack, HitTime + (Length - HitAnimTime), false);
}

void ATerSilkTrapSpider::AttackHitCheck()
{
	// 판정 이후는 원래 속도로 재생한다.
	GetMesh()->SetPlayRate(1.0f);
	UWorld* World = GetWorld();
	if (!World) return;

	const FVector Center = GetActorLocation() + GetActorForwardVector() * AttackReach;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerSilkTrapSpiderMelee), false, this);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByProfile(Overlaps, Center, FQuat::Identity, TEXT("EnemyAttack"), FCollisionShape::MakeSphere(AttackRadius), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		const APawn* VictimPawn = Cast<APawn>(Victim);
		if (!VictimPawn || !VictimPawn->IsPlayerControlled() || !Victim->Implements<UTerDamageable>()) continue;

		FVector Closest = Victim->GetActorLocation();
		if (const UPrimitiveComponent* Component = Overlap.GetComponent()) Component->GetClosestPointOnCollision(Center, Closest);
		FHitResult Hit;
		Hit.HitObjectHandle = FActorInstanceHandle(Victim);
		Hit.Component = Overlap.Component;
		Hit.Location = Hit.ImpactPoint = Closest;
		Hit.ImpactNormal = (Center - Closest).GetSafeNormal();
		Hit.TraceStart = GetActorLocation();
		Hit.TraceEnd = Closest;

		FTerCombatHitDispatchParams HitParams;
		HitParams.SourceAbilitySystem = AbilitySystem;
		HitParams.Target = Victim;
		HitParams.SourceObject = this;
		HitParams.HitResult = Hit;
		HitParams.HitId = TEXT("SilkTrapSpiderMelee");
		HitParams.AttackDirection = (Victim->GetActorLocation() - GetActorLocation()).GetSafeNormal();
		HitParams.bCanBeGuarded = true;
		HitParams.FixedDamage = GetPlayerShield(Victim) > 0.0f ? MeleeDamage : MeleeNoShieldDamage;
		HitParams.PoiseDamage = MeleePoiseDamage;
		HitParams.ReactionStage = TerCombatGameplayTags::Reaction_Light;
		FTerCombatHitDispatcher::Dispatch(HitParams);
		break;
	}
}

void ATerSilkTrapSpider::EndAttack()
{
	bAttacking = false;
	NextAttackTime = GetWorld()->GetTimeSeconds() + AttackCooldown;
}

bool ATerSilkTrapSpider::HandleCombatHit(const FVector& HitDirection, AActor* Attacker)
{
	if (GetTrapState() != ETerSilkTrapState::Active || bDying) return false;

	// 어느 쪽이든 공격을 끊고 그 자리에 멈춘다. 이후의 피격은 무시한다.
	bDying = true;
	GetWorldTimerManager().ClearTimer(AttackHitTimer);
	GetWorldTimerManager().ClearTimer(AttackEndTimer);
	bAttacking = false;
	GetCharacterMovement()->StopMovementImmediately();

	if (bHitByPerfectGuardCounter)
	{
		// 공격을 패링당하면 선 채로 바로 달아오르다가 ParryFuseTime 뒤 제자리에서 플레이어에게 피해를 주며 터진다.
		PlayAnim(IdleAnim, true);
		StartHeatFuse(ParryFuseTime, true);
		return true;
	}

	// 그 외의 공격에 맞으면 스파이더마인처럼 그 자리에서 뒤로 넘어져 달아오르다가 피해 없이 터진다.
	PlayAnim(KnockAnim, false);
	GetWorldTimerManager().SetTimer(KnockTimer, this, &ThisClass::StartKnockFuse, KnockAnimLandTime, false);
	return true;
}
