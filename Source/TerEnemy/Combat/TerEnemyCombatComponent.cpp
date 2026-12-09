#include "TerEnemyCombatComponent.h"
#include "Animation/AnimInstance.h"
#include "Character/TerCharacter.h"
#include "Character/TerWalkerCharacter.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Squad/TerWalkerSquadSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "AbilitySystemComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/Message/TerEnemyDeathMessage.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Ability/TerGA_AssaultRifleWalkerAttack.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"
#include "Ability/TerGA_SniperWalkerAttack.h"
#include "Ability/TerGA_MinigunWalkerAttack.h"
#include "Character/TerMeleeWalkerCharacter.h"
#include "Character/TerMinigunWalkerCharacter.h"
#include "Character/TerSniperRifleWalkerCharacter.h"
#include "Common/TerEnemyNativeGameplayTags.h"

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

void UTerEnemyCombatComponent::HandleAttackResolved(const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution)
{
	Super::HandleAttackResolved(EffectContext, CombatHitData, Resolution);
	static const FName RifleShot(TEXT("RifleShot"));
	static const FName MinigunShot(TEXT("MinigunShot"));
	if (Resolution.bArmorOnly || Resolution.DefenseResult != ETerDamageDefenseResult::PerfectGuard
		|| (CombatHitData.GetHitId() != RifleShot && CombatHitData.GetHitId() != MinigunShot)) return;
	ATerRifleWalkerCharacter* Rifle = Cast<ATerRifleWalkerCharacter>(GetOwner());
	const FHitResult* Hit = EffectContext.GetHitResult();
	// 플레이어가 총알 반사 스킬로 되돌려 보낸 탄은 튕김 연출을 생략한다.
	if (Rifle && Hit && !Resolution.bShotReflected) Rifle->PlayDeflectedShotVFX(*Hit);
}

// 적 피격 시 추가 동작
void UTerEnemyCombatComponent::HandleDamageResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution)
{
	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(GetOwner());
	if (!Enemy || IsDead()) return;

	// Minigun Walker 는 연속 피격 시 약피격 반응 대신 등 뒤면 회전 사격, 정면 쪽이면 밀치기를 시작할 수 있다(시작하면 아래 반응이 None 이 된다).
	if (ATerMinigunWalkerCharacter* Minigun = Cast<ATerMinigunWalkerCharacter>(Enemy); Minigun && !Resolution.bKilled)
	{
		const FTerCombatReactionResult PendingReaction = ResolveHitReaction(CombatHitData, Resolution);
		if (!Minigun->TryStartSpinFireForHit(PendingReaction)) Minigun->TryStartShoveForHit(PendingReaction);
	}

	const bool bShouldApplyKnockback = ResolveHitReaction(CombatHitData, Resolution).Reaction != ETerCombatReaction::None;
	Super::HandleDamageResolved(EffectContext, CombatHitData, Resolution);
	if (IsDead()) return;
	
	const FTerCombatReactionResult ActiveResult = GetActiveReactionResult();
	const bool bStrongHitReaction = ActiveResult.Reaction == ETerCombatReaction::PoiseBroken 
		&& (ActiveResult.ReactionStage == TerCombatGameplayTags::Reaction_Medium 
		|| ActiveResult.ReactionStage == TerCombatGameplayTags::Reaction_Large
		|| ActiveResult.ReactionStage == TerCombatGameplayTags::Reaction_Falldown);
	
	// 이번 타격이 피격 반응을 유발할 때만 넉백을 적용한다.
	if (bStrongHitReaction)
	{
		EndKnockback(); // 강한 넉백 모션은 자체 루트모션 있어서 넉백 적용 안함
		NotifyAttackEnd(); // 공격이 일시정지로 유지돼도 강한 경직 몽타주의 루트모션은 써야 한다
	}
	else if (bShouldApplyKnockback)
	{
		ApplyKnockback(CombatHitData.GetAttackDirection());
	}
	
	// 플레이어 미발견 상태에서 피격 시 플레이어 인지 처리 
	const UAbilitySystemComponent* SourceASC = EffectContext.GetOriginalInstigatorAbilitySystemComponent();
	ATerCharacter* Player = SourceASC ? Cast<ATerCharacter>(SourceASC->GetAvatarActor()) : nullptr;
	if (!IsValid(Enemy->TargetPlayer))
	{
		UTerWalkerSquadSubsystem::JoinSquad(Enemy, Player);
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
	if (!IsDead())
	{
		return;
	}

	AActor* Owner = GetOwner();
	const ATerWalkerCharacter* Walker = Cast<ATerWalkerCharacter>(Owner);
	const ATerWalkerCharacter* RewardSource = Walker ? Walker : GetDefault<ATerWalkerCharacter>();
	const FTerEnemyDeathMessage Message = {Owner, RewardSource->GetKillNuxReward()};
	UGameplayMessageSubsystem::Get(GetWorld()).BroadcastMessage(TerCombatGameplayTags::Event_EnemyDeath, Message);
}

// 넉백 처리
void UTerEnemyCombatComponent::ApplyKnockback(const FVector& AttackDirection)
{
	ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(GetOwner());
	UCharacterMovementComponent* Movement = Enemy ? Enemy->GetCharacterMovement() : nullptr;
	if (!Movement) return;
	
	EndKnockback();

	const FVector Direction = AttackDirection.GetSafeNormal2D();
	TSharedPtr<FRootMotionSource_MoveToForce> Source = MakeShared<FRootMotionSource_MoveToForce>();
	Source->InstanceName = TEXT("EnemyKnockback");
	Source->AccumulateMode = ERootMotionAccumulateMode::Override;
	Source->Priority = 1000;
	Source->StartLocation = Enemy->GetActorLocation();
	Source->TargetLocation = Source->StartLocation + Direction * KnockbackDistance;
	Source->Duration = KnockbackDuration;
	Source->bRestrictSpeedToExpected = true;
	Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	Source->FinishVelocityParams.ClampVelocity = 0.0f;
	KnockbackRootMotionSourceID = Movement->ApplyRootMotionSource(Source);
	if (KnockbackRootMotionSourceID == static_cast<uint16>(ERootMotionSourceID::Invalid)) return;

	UAnimInstance* AnimInstance = Enemy->GetMesh() ? Enemy->GetMesh()->GetAnimInstance() : nullptr;
	if (IsValid(AnimInstance) && !bRootMotionSuppressedByKnockback)
	{
		KnockbackAnimInstance = AnimInstance;
		PreviousKnockbackRootMotionMode = AnimInstance->RootMotionMode;
		AnimInstance->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	}
	
	// 공격 중인지 확인
	bWaitForAttackEnd = Enemy && Enemy->IsAttackActive();
	
	bKnockbackActive = true;
	bRootMotionSuppressedByKnockback = true;
	
	// 넉백 중에만 Tick 실행
	SetComponentTickEnabled(true);
}

void UTerEnemyCombatComponent::EndKnockback()
{
	bKnockbackActive = false;
	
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
	
	UAnimInstance* AnimInstance = KnockbackAnimInstance.Get();
	if (IsValid(AnimInstance) && !bWaitForAttackEnd && bRootMotionSuppressedByKnockback)
	{
		AnimInstance->SetRootMotionMode(PreviousKnockbackRootMotionMode);
		bRootMotionSuppressedByKnockback = false;
	}
	
	SetComponentTickEnabled(false);
}

// 공격을 마치고 루트모션 복구하기 위해 생성함. 공격 마치기 전에 루트모션 복구하면 넉백 후 다시 되돌아온다.
void UTerEnemyCombatComponent::NotifyAttackEnd()
{
	bWaitForAttackEnd = false;
	
	UAnimInstance* AnimInstance = KnockbackAnimInstance.Get();
	if (IsValid(AnimInstance) && !bKnockbackActive && bRootMotionSuppressedByKnockback)
	{
		AnimInstance->SetRootMotionMode(PreviousKnockbackRootMotionMode);
		bRootMotionSuppressedByKnockback = false;
	}
}

// Enemy 무기 든 상태 / 들지 않은 상태
UAnimMontage* UTerEnemyCombatComponent::ResolveReactionMontage(const FTerCombatReactionResult& Result, const FVector& AttackDirection) const
{
	const ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(GetOwner());
	if (!IsValid(Enemy)) return nullptr;

	// Minigun Walker 는 총을 내린 자세면 DrawnFalse 단계 몽타주(낮춤 피격)를 먼저 쓴다. 비어 있으면 조준 피격으로 대체.
	if (const ATerMinigunWalkerCharacter* Minigun = Cast<ATerMinigunWalkerCharacter>(Enemy);
		Minigun && !Minigun->bAimStance && Result.Reaction == ETerCombatReaction::PoiseBroken)
	{
		if (UAnimMontage* LowMontage = ResolveStageReactionMontage(DrawnFalseReactionStageMontages, Result.ReactionStage, AttackDirection))
		{
			return LowMontage;
		}
	}

	// Melee walker가 아니면 부모 함수가 BP의 ReactionMontages를 읽도록 한다.
	const ATerMeleeWalkerCharacter* MeleeEnemy = Cast<ATerMeleeWalkerCharacter>(Enemy);
	if (!MeleeEnemy) return Super::ResolveReactionMontage(Result, AttackDirection);
	
	const bool bIsDrawing = MeleeEnemy->IsDrawMontageRunning();
	if (Result.Reaction == ETerCombatReaction::Death && (bIsDrawing || !MeleeEnemy->IsWeaponSheathed()))
		if (const auto* Override = ReactionMontageOverrides.Find(Result.Reaction)) return Override->Get();
	if (MeleeEnemy->bDrawn || bIsDrawing) return Super::ResolveReactionMontage(Result, AttackDirection);
	if (Result.Reaction == ETerCombatReaction::PoiseBroken)
	{
		return ResolveStageReactionMontage(DrawnFalseReactionStageMontages, Result.ReactionStage, AttackDirection);
	}
	const FTerCombatReactionMontages* Montages = DrawnFalseReactionMontageMap.Find(Result.Reaction);
	return Montages ? Montages->Resolve(Enemy, AttackDirection) : nullptr;
}

void UTerEnemyCombatComponent::AppendReactionPreservedAbilityTags(const FTerCombatReactionResult& Result, FGameplayTagContainer& PreservedAbilities) const
{
	Super::AppendReactionPreservedAbilityTags(Result, PreservedAbilities);

	const ATerAssaultRifleWalkerCharacter* Enemy = Cast<ATerAssaultRifleWalkerCharacter>(GetOwner());
	if (IsValid(Enemy) && Enemy->ShouldPreserveAttackForReaction(Result))
	{
		PreservedAbilities.AddTag(TerEnemyNativeGameplayTags::Ability_AssaultRifleWalkerAttack);
	}

	const ATerSniperRifleWalkerCharacter* Sniper = Cast<ATerSniperRifleWalkerCharacter>(GetOwner());
	if (IsValid(Sniper) && Sniper->ShouldPreserveAttackForReaction(Result))
	{
		PreservedAbilities.AddTag(TerEnemyNativeGameplayTags::Ability_SniperWalkerAttack);
	}

	const ATerMinigunWalkerCharacter* Minigun = Cast<ATerMinigunWalkerCharacter>(GetOwner());
	if (IsValid(Minigun) && Minigun->ShouldPreserveAttackForReaction(Result))
	{
		PreservedAbilities.AddTag(TerEnemyNativeGameplayTags::Ability_MinigunWalkerAttack);
	}
}

bool UTerEnemyCombatComponent::PlayReactionAnimation(const FTerCombatReactionResult& Result, const FVector& AttackDirection, const FTerCombatReactionMontages* OneShotMontages)
{
	ATerAssaultRifleWalkerCharacter* Enemy = Cast<ATerAssaultRifleWalkerCharacter>(GetOwner());
	if (IsValid(Enemy) && Enemy->ShouldPreserveAttackForReaction(Result))
	{
		Enemy->GetActiveAssaultRifleAttackGA()->PauseForHitReaction();
	}

	ATerSniperRifleWalkerCharacter* Sniper = Cast<ATerSniperRifleWalkerCharacter>(GetOwner());
	if (IsValid(Sniper) && Sniper->ShouldPreserveAttackForReaction(Result))
	{
		Sniper->GetActiveSniperAttackGA()->PauseForHitReaction();
	}

	ATerMinigunWalkerCharacter* Minigun = Cast<ATerMinigunWalkerCharacter>(GetOwner());
	if (IsValid(Minigun) && Minigun->ShouldPreserveAttackForReaction(Result))
	{
		Minigun->GetActiveMinigunAttackGA()->PauseForHitReaction();
	}

	// 장갑 파괴 반응처럼 피격 데이터가 지정한 1회용 몽타주는 칼을 뽑은 자세용이므로,
	// 발도 중이거나 발도를 마친 경우 해당 몽타주를 사용할 수 있다.
	ATerMeleeWalkerCharacter* Walker = Cast<ATerMeleeWalkerCharacter>(GetOwner());
	const bool bWasDrawing = IsValid(Walker) && Walker->IsDrawMontageRunning();
	if (OneShotMontages && IsValid(Walker) && !bWasDrawing &&
		Walker->IsWeaponSheathed())
	{
		OneShotMontages = nullptr;
	}

	const bool bPlaying = Super::PlayReactionAnimation(Result, AttackDirection, OneShotMontages);
	if (bPlaying && bWasDrawing && IsValid(Walker))
	{
		// 피격이 끝났을 때도 발도 피격에 사용한 자세를 유지한다.
		Walker->bDrawn = true;
		Walker->bCombatPose = true;
		Walker->SyncSwordAttachment();
	}
	return bPlaying;
}

// Dodge 시 피격당해도 애니메이션 취소와 피격 리액션을 취하지 안하고 Dodge를 지속하기 위한 오버라이드.
FTerCombatReactionResult UTerEnemyCombatComponent::ResolveHitReaction(const FTerCombatHitData& CombatHitData, const FTerDamageResolution& Resolution) const
{
	const ATerWalkerCharacter* Enemy = Cast<ATerWalkerCharacter>(GetOwner());
	if (IsValid(Enemy) && Enemy->bIsDodging) return {};
	// 밀치기 중에도 회피처럼 피격 반응 없이 동작을 이어 간다.
	const ATerMinigunWalkerCharacter* Minigun = Cast<ATerMinigunWalkerCharacter>(Enemy);
	if (IsValid(Minigun) && Minigun->IsShoving()) return {};

	// 회전 사격(요청·전조·회전) 중에는 약피격 반응 없이 이어 간다(강피격 등 큰 반응만 끊는다).
	const FTerCombatReactionResult Result = Super::ResolveHitReaction(CombatHitData, Resolution);
	if (IsValid(Minigun) && Minigun->IsSpinFireActive() && Result.Reaction == ETerCombatReaction::PoiseBroken
		&& Result.ReactionStage == TerCombatGameplayTags::Reaction_Light) return {};
	return Result;
}
