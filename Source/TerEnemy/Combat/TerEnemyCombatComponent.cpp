#include "TerEnemyCombatComponent.h"

#include "Animation/AnimInstance.h"
#include "Character/TerCharacter.h"
#include "Character/TerWalkerCharacter.h"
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

	const bool bShouldApplyKnockback = ResolveHitReaction(CombatHitData, Resolution).Reaction != ETerCombatReaction::None;
	Super::HandleDamageResolved(EffectContext, CombatHitData, Resolution);
	if (IsDead()) return;
	
	// 이번 타격이 피격 반응을 유발할 때만 넉백을 적용한다.
	if (bShouldApplyKnockback)
	{
		ApplyKnockback(CombatHitData.GetAttackDirection());
	}
	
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
