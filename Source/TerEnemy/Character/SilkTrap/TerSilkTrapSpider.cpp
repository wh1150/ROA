#include "Character/SilkTrap/TerSilkTrapSpider.h"

#include "Animation/AnimSequence.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

ATerSilkTrapSpider::ATerSilkTrapSpider(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	ExplosionHitId = TEXT("SilkTrapSpiderLeap");
}

void ATerSilkTrapSpider::BeginPlay()
{
	Super::BeginPlay();
	SetBlocksCharacters(true);
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
}

void ATerSilkTrapSpider::TickTrap(const float DeltaSeconds, APawn* Player)
{
	if (!Player) return;
	const FVector PlayerLocation = Player->GetActorLocation();
	const float Distance = FVector::Dist(PlayerLocation, GetActorLocation());

	if (GetTrapState() == ETerSilkTrapState::Airborne)
	{
		if (bLeapLaunched && Distance <= LeapExplodeDistance) Explode(true, false);
		else if (!bLeapLaunched) FaceTowards(PlayerLocation, DeltaSeconds, 12.0f);
		return;
	}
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
	PlayAnim(Anim, false);
	const float Length = Anim->GetPlayLength();
	GetWorldTimerManager().SetTimer(AttackHitTimer, this, &ThisClass::AttackHitCheck, FMath::Max(Length * AttackHitTimeRatio, 0.01f), false);
	GetWorldTimerManager().SetTimer(AttackEndTimer, this, &ThisClass::EndAttack, Length, false);
}

void ATerSilkTrapSpider::AttackHitCheck()
{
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
		HitParams.FixedDamage = MeleeDamage;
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
	if (GetTrapState() != ETerSilkTrapState::Active) return false;
	StartLeap();
	return true;
}

void ATerSilkTrapSpider::StartLeap()
{
	// 공격을 끊고 예비 동작 후 뛰어든다. 이후의 피격은 무시한다(Airborne).
	GetWorldTimerManager().ClearTimer(AttackHitTimer);
	GetWorldTimerManager().ClearTimer(AttackEndTimer);
	bAttacking = false;
	SetState(ETerSilkTrapState::Airborne);
	GetCharacterMovement()->StopMovementImmediately();
	PlayAnim(LeapAnim, false);
	if (LeapWindup > 0.0f) GetWorldTimerManager().SetTimer(LeapTimer, this, &ThisClass::Launch, LeapWindup, false);
	else Launch();
}

void ATerSilkTrapSpider::Launch()
{
	const APawn* Player = GetTargetPlayer();
	if (!Player)
	{
		Explode(true, false);
		return;
	}

	// 플레이어의 현재 위치를 향해 포물선으로 뛰어든다. 플레이어와 부딪히지 않게 캡슐 충돌을 끈다.
	SetBlocksCharacters(false);
	FVector LaunchVelocity;
	const bool bSolved = UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, LaunchVelocity, GetActorLocation(),
		Player->GetActorLocation(), GetCharacterMovement()->GetGravityZ(), LeapArc);
	if (!bSolved) LaunchVelocity = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal() * 1200.0f + FVector(0.0, 0.0, 400.0);
	bLeapLaunched = true;
	LaunchCharacter(LaunchVelocity, true, true);
}

void ATerSilkTrapSpider::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	// 추격 중 턱에서 떨어진 착지는 무시한다. 뛰어든 착지만 폭발한다.
	if (GetTrapState() == ETerSilkTrapState::Airborne && bLeapLaunched) Explode(true, false);
}
