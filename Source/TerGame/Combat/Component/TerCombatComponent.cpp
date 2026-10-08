#include "Combat/Component/TerCombatComponent.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/Component/TerPoiseComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "TimerManager.h"

UAnimMontage* FTerCombatReactionMontages::Resolve(
	const AActor* Target,
	const FVector& AttackDirection) const
{
	if (!Target)
	{
		return Fallback;
	}

	const FVector DirectionToAttacker = -AttackDirection.GetSafeNormal2D();
	if (DirectionToAttacker.IsNearlyZero())
	{
		return Fallback;
	}

	const float ForwardDot = FVector::DotProduct(Target->GetActorForwardVector(), DirectionToAttacker);
	const float RightDot = FVector::DotProduct(Target->GetActorRightVector(), DirectionToAttacker);
	UAnimMontage* DirectionalMontage = nullptr;
	if (FMath::Abs(ForwardDot) >= FMath::Abs(RightDot))
	{
		DirectionalMontage = ForwardDot >= 0.0f ? Front.Get() : Back.Get();
	}
	else
	{
		DirectionalMontage = RightDot >= 0.0f ? Right.Get() : Left.Get();
	}
	return DirectionalMontage ? DirectionalMontage : Fallback.Get();
}

UTerCombatComponent::UTerCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerCombatComponent::InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystemComponent)
{
	if (AbilitySystemComponent.Get() == InAbilitySystemComponent)
	{
		return;
	}

	UninitializeFromAbilitySystem();
	AbilitySystemComponent = InAbilitySystemComponent;
	PoiseComponent = GetOwner() ? GetOwner()->FindComponentByClass<UTerPoiseComponent>() : nullptr;
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		ClearOwnedStateTags();
	}
	bRegenerativeArmorBroken = false;
}

void UTerCombatComponent::UninitializeFromAbilitySystem()
{
	StopReactionAnimation();
	ClearArmorRecoveryTimers();
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		if (GetOwner() && GetOwner()->HasAuthority() && AbilitySystem->GetAvatarActor() == GetOwner())
		{
			ClearOwnedStateTags();
		}
	}

	AbilitySystemComponent.Reset();
	PoiseComponent.Reset();
	ActiveReaction = ETerCombatReaction::None;
	bDead = false;
	bRegenerativeArmorBroken = false;
}

void UTerCombatComponent::HandleDamageResolved(
	const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || !GetOwner() || !GetOwner()->HasAuthority() || bDead)
	{
		return;
	}

	if (Resolution.RegenerativeArmorDamage > 0.0f)
	{
		const float Armor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
		if (Armor <= 0.0f)
		{
			if (!bRegenerativeArmorBroken)
			{
				bRegenerativeArmorBroken = true;
				ClearArmorRecoveryTimers();
				if (BrokenArmorRecoveryDelay <= 0.0f)
				{
					RecoverBrokenArmor();
				}
				else if (UWorld* World = GetWorld())
				{
					World->GetTimerManager().SetTimer(
						BrokenArmorRecoveryTimerHandle,
						this,
						&ThisClass::RecoverBrokenArmor,
						BrokenArmorRecoveryDelay,
						false);
				}
			}
		}
		else if (!bRegenerativeArmorBroken)
		{
			ScheduleArmorRecovery();
		}
	}

	if (Resolution.bKilled)
	{
		EnterDeath(CombatHitData.GetAttackDirection());
		return;
	}
	if (Resolution.DefenseResult == ETerDamageDefenseResult::GuardBroken)
	{
		BeginReaction(ETerCombatReaction::GuardBroken, CombatHitData.GetAttackDirection());
	}
	else if (Resolution.bArmorDepleted)
	{
		BeginReaction(ETerCombatReaction::ArmorDepleted, CombatHitData.GetAttackDirection());
	}
	else if (Resolution.bPoiseBroken)
	{
		BeginReaction(ETerCombatReaction::PoiseBroken, CombatHitData.GetAttackDirection());
	}
}

void UTerCombatComponent::FinishReaction()
{
	if (bDead || ActiveReaction == ETerCombatReaction::None)
	{
		return;
	}

	const ETerCombatReaction FinishedReaction = ActiveReaction;
	StopReactionAnimation();
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
	}
	ActiveReaction = ETerCombatReaction::None;
	OnReactionFinished.Broadcast(FinishedReaction);
}

void UTerCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

void UTerCombatComponent::BeginReaction(const ETerCombatReaction Reaction, const FVector& AttackDirection)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead || Reaction == ETerCombatReaction::None || Reaction == ETerCombatReaction::Death)
	{
		return;
	}

	const bool bRepeatGuardBreak = Reaction == ETerCombatReaction::GuardBroken
		&& ActiveReaction == ETerCombatReaction::GuardBroken;
	if (ActiveReaction != ETerCombatReaction::None && !bRepeatGuardBreak)
	{
		return;
	}

	ActiveReaction = Reaction;
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 1);
	if (IsStaggered())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 1);
	}
	AbilitySystem->CancelAbilities();
	if (UTerPoiseComponent* Poise = PoiseComponent.Get())
	{
		Poise->ClearAttackHyperArmor();
	}
	PlayReactionAnimation(Reaction, AttackDirection);
	OnReactionRequested.Broadcast(Reaction, AttackDirection);
}

void UTerCombatComponent::EnterDeath(const FVector& AttackDirection)
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead)
	{
		return;
	}

	bDead = true;
	ActiveReaction = ETerCombatReaction::Death;
	StopReactionAnimation();
	ClearArmorRecoveryTimers();
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
	AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 1);
	AbilitySystem->CancelAbilities();
	if (UTerPoiseComponent* Poise = PoiseComponent.Get())
	{
		Poise->ClearAttackHyperArmor();
	}
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		Character->GetCharacterMovement()->DisableMovement();
	}
	// 시체는 남기되 이동 차단과 공격 판정 대상에서 제외한다.
	GetOwner()->SetActorEnableCollision(false);
	PlayReactionAnimation(ETerCombatReaction::Death, AttackDirection);
	OnReactionRequested.Broadcast(ETerCombatReaction::Death, AttackDirection);
}

bool UTerCombatComponent::PlayReactionAnimation(
	const ETerCombatReaction Reaction,
	const FVector& AttackDirection)
{
	const FTerCombatReactionMontages* Montages = ReactionMontages.Find(Reaction);
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* AnimInstance = Character && Character->GetMesh()
		? Character->GetMesh()->GetAnimInstance()
		: nullptr;
	UAnimMontage* Montage = Montages ? Montages->Resolve(Character, AttackDirection) : nullptr;
	if (!AnimInstance || !Montage)
	{
		return false;
	}

	StopReactionAnimation();
	if (AnimInstance->Montage_Play(Montage) <= 0.0f)
	{
		return false;
	}
	if (Reaction == ETerCombatReaction::Death)
	{
		// 사망 자세를 유지하도록 이 재생 인스턴스만 마지막 프레임에서 멈춘다.
		if (FAnimMontageInstance* MontageInstance = AnimInstance->GetActiveInstanceForMontage(Montage))
		{
			MontageInstance->bEnableAutoBlendOut = false;
		}
	}

	ReactionAnimInstance = AnimInstance;
	ActiveReactionMontage = Montage;
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::HandleReactionMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, Montage);
	return true;
}

void UTerCombatComponent::StopReactionAnimation()
{
	UAnimInstance* AnimInstance = ReactionAnimInstance.Get();
	UAnimMontage* Montage = ActiveReactionMontage;
	ReactionAnimInstance.Reset();
	ActiveReactionMontage = nullptr;
	if (AnimInstance && Montage && AnimInstance->Montage_IsActive(Montage))
	{
		AnimInstance->Montage_Stop(0.1f, Montage);
	}
}

void UTerCombatComponent::HandleReactionMontageEnded(UAnimMontage* Montage, const bool bInterrupted)
{
	(void)bInterrupted;
	if (Montage != ActiveReactionMontage)
	{
		return;
	}

	ReactionAnimInstance.Reset();
	ActiveReactionMontage = nullptr;
	if (!bDead)
	{
		FinishReaction();
	}
}

void UTerCombatComponent::ScheduleArmorRecovery()
{
	if (ArmorRecoveryDelay <= 0.0f)
	{
		BeginArmorRecovery();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ArmorRecoveryTickTimerHandle);
		World->GetTimerManager().SetTimer(
			ArmorRecoveryDelayTimerHandle,
			this,
			&ThisClass::BeginArmorRecovery,
			ArmorRecoveryDelay,
			false);
	}
}

void UTerCombatComponent::BeginArmorRecovery()
{
	if (bDead || bRegenerativeArmorBroken)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		const float Interval = FMath::Max(0.01f, ArmorRecoveryTickInterval);
		World->GetTimerManager().SetTimer(
			ArmorRecoveryTickTimerHandle,
			this,
			&ThisClass::RecoverArmorTick,
			Interval,
			true);
	}
}

void UTerCombatComponent::RecoverArmorTick()
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead || bRegenerativeArmorBroken)
	{
		ClearArmorRecoveryTimers();
		return;
	}

	const float MaxArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	const float CurrentArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const float RecoveredArmor = FMath::Min(
		MaxArmor,
		CurrentArmor + MaxArmor * FMath::Max(0.0f, ArmorRecoveryRatePerSecond) * FMath::Max(0.01f, ArmorRecoveryTickInterval));
	AbilitySystem->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(), RecoveredArmor);
	if (RecoveredArmor >= MaxArmor)
	{
		ClearArmorRecoveryTimers();
	}
}

void UTerCombatComponent::RecoverBrokenArmor()
{
	UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get();
	if (!AbilitySystem || bDead)
	{
		return;
	}

	const float MaxArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	const float CurrentArmor = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	AbilitySystem->SetNumericAttributeBase(
		UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(),
		FMath::Max(CurrentArmor, MaxArmor * FMath::Clamp(BrokenArmorRecoveryRatio, 0.0f, 1.0f)));
	bRegenerativeArmorBroken = false;
	BeginArmorRecovery();
}

void UTerCombatComponent::ClearArmorRecoveryTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ArmorRecoveryDelayTimerHandle);
		World->GetTimerManager().ClearTimer(ArmorRecoveryTickTimerHandle);
		World->GetTimerManager().ClearTimer(BrokenArmorRecoveryTimerHandle);
	}
}

void UTerCombatComponent::ClearOwnedStateTags()
{
	if (UAbilitySystemComponent* AbilitySystem = AbilitySystemComponent.Get())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Reacting, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Staggered, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Dead, 0);
	}
}
