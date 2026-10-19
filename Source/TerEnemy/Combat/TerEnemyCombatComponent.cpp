#include "TerEnemyCombatComponent.h"

#include "Animation/AnimInstance.h"
#include "Character/TerCharacter.h"
#include "Character/TerWalkerCharacter.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Common/TerWalkerSquadSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"

UTerEnemyCombatComponent::UTerEnemyCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UTerEnemyCombatComponent::UninitializeFromAbilitySystem()
{
	EndKnockback();
	Super::UninitializeFromAbilitySystem();
}

// 적 피격 시 추가 동작
void UTerEnemyCombatComponent::HandleDamageResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution)
{
	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(GetOwner());
	if (!Enemy || IsDead()) return;

	Super::HandleDamageResolved(EffectContext, CombatHitData, Resolution);
	if (IsDead()) return;
	
	// 피격 시 넉백
	ApplyKnockback(CombatHitData.GetAttackDirection());
	
	// 플레이어 미발견 상태에서 피격 시 플레이어 인지 처리 
	const UAbilitySystemComponent* SourceASC = EffectContext.GetOriginalInstigatorAbilitySystemComponent();
	ATerCharacter* Player = SourceASC ? Cast<ATerCharacter>(SourceASC->GetAvatarActor()) : nullptr;
	if (!IsValid(Enemy->TargetPlayer))
	{
		if (UTerWalkerSquadSubsystem* SquadSubsystem = GetWorld()->GetSubsystem<UTerWalkerSquadSubsystem>())
		{
			SquadSubsystem->ReportPlayerDetected(Enemy, Player);
		}
	}
}

// 넉백 중에만 Tick 실행됨. 넉백 완료 시 EndKnockback 호출한다.
void UTerEnemyCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement || IsDead())
	{
		EndKnockback();
		return;
	}

	const TSharedPtr<FRootMotionSource> Source = Movement->GetRootMotionSourceByID(KnockbackRootMotionSourceID);
	if (!Source.IsValid() || Source->Status.HasFlag(ERootMotionSourceStatusFlags::Finished) || Source->Status.HasFlag(ERootMotionSourceStatusFlags::MarkedForRemoval))
	{
		EndKnockback();
	}
}

void UTerEnemyCombatComponent::EnterDeath(const FVector& AttackDirection)
{
	EndKnockback();
	Super::EnterDeath(AttackDirection);
}

// 넉백 처리
void UTerEnemyCombatComponent::ApplyKnockback(const FVector& AttackDirection)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement) return;
	
	EndKnockback();

	const FVector Direction = AttackDirection.GetSafeNormal2D();
	TSharedPtr<FRootMotionSource_MoveToForce> Source = MakeShared<FRootMotionSource_MoveToForce>();
	Source->InstanceName = TEXT("EnemyKnockback");
	Source->AccumulateMode = ERootMotionAccumulateMode::Override;
	Source->Priority = 1000;
	Source->StartLocation = Character->GetActorLocation();
	Source->TargetLocation = Source->StartLocation + Direction * KnockbackDistance;
	Source->Duration = KnockbackDuration;
	Source->bRestrictSpeedToExpected = true;
	Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	Source->FinishVelocityParams.ClampVelocity = 0.0f;
	KnockbackRootMotionSourceID = Movement->ApplyRootMotionSource(Source);
	if (KnockbackRootMotionSourceID == static_cast<uint16>(ERootMotionSourceID::Invalid)) return;

	if (UAnimInstance* AnimInstance = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr)
	{
		KnockbackAnimInstance = AnimInstance;
		PreviousKnockbackRootMotionMode = AnimInstance->RootMotionMode;
		AnimInstance->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	}
	
	// 넉백 중에만 Tick 실행
	SetComponentTickEnabled(true);
}

void UTerEnemyCombatComponent::EndKnockback()
{
	if (KnockbackRootMotionSourceID != static_cast<uint16>(ERootMotionSourceID::Invalid))
	{
		if (const ACharacter* Character = Cast<ACharacter>(GetOwner()))
		{
			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				Movement->RemoveRootMotionSourceByID(KnockbackRootMotionSourceID);
			}
		}
		KnockbackRootMotionSourceID = static_cast<uint16>(ERootMotionSourceID::Invalid);
	}
	
	if (UAnimInstance* AnimInstance = KnockbackAnimInstance.Get())
	{
		AnimInstance->SetRootMotionMode(PreviousKnockbackRootMotionMode);
	}
	
	KnockbackAnimInstance.Reset();
	SetComponentTickEnabled(false);
}

// 플레이어의 약/강 공격에 따른 리액션 선택.
ETerCombatReaction UTerEnemyCombatComponent::ResolveHitReaction(const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) const
{
	const ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(GetOwner());
	if (!Enemy) return ETerCombatReaction::None;
	
	// 적이 강공격 중 Poise가 있으면 공격을 계속한다.
	//if (Enemy->IsStrongAttackActive() && !Resolution.bPoiseBroken) return ETerCombatReaction::None;

	return CombatHitData.AttackType == ETerAttackType::Weak ? ETerCombatReaction::HitWeak : ETerCombatReaction::HitStrong;
}

// Enemy 무기 든 상태 / 들지 않은 상태
UAnimMontage* UTerEnemyCombatComponent::ResolveReactionMontage(ETerCombatReaction Reaction, const FVector& AttackDirection) const
{
	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(GetOwner());
	const FTerCombatReactionMontages* Montages = ReactionMontages.Find(Reaction);
	if (!Enemy->bDrawn)
	{
		Montages = DrawnFalseReactionMontageMap.Find(Reaction);
	}
	
	return Montages->Resolve(Enemy, AttackDirection);
}
