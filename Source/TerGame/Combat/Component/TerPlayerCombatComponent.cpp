#include "Combat/Component/TerPlayerCombatComponent.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Camera/TerCameraMessages.h"
#include "Camera/TerCameraTags.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerTimeControlSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/Pawn.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#include "Sound/TerSoundSubsystem.h"
#include "TimerManager.h"

UTerPlayerCombatComponent::UTerPlayerCombatComponent()
{
	FRichCurve* SlowMotionCurve = PerfectGuardSlowMotionCurve.GetRichCurve();
	SlowMotionCurve->AddKey(0.0f, 0.2f);
	SlowMotionCurve->AddKey(0.4f, 0.2f);
	SlowMotionCurve->AddKey(1.0f, 1.0f);
	FRichCurve* DodgeCurve = DodgeSlowMotionCurve.GetRichCurve();
	DodgeCurve->AddKey(0.0f, 0.2f);
	DodgeCurve->AddKey(0.4f, 0.2f);
	DodgeCurve->AddKey(1.0f, 1.0f);
}

void UTerPlayerCombatComponent::UninitializeFromAbilitySystem()
{
	EndDodgeInvulnerability();
	ClearArmorRecoveryTimers();
	bRegenerativeArmorBroken = false;
	Super::UninitializeFromAbilitySystem();
}

void UTerPlayerCombatComponent::HandleDamageResolved(
	const FTerGameplayEffectContext& EffectContext,
	const FTerCombatHitData& CombatHitData,
	const FTerDamageResolution& Resolution)
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!AbilitySystem || !GetOwner() || !GetOwner()->HasAuthority() || IsDead())
	{
		return;
	}

	if (Resolution.DefenseResult == ETerDamageDefenseResult::Dodged)
	{
		if (!bDodgeSucceeded)
		{
			bDodgeSucceeded = true;
			const ATerCharacter* Character = Cast<ATerCharacter>(GetOwner());
			const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
			const UTerCharacterMovementProfile* Profile = Movement ? Movement->GetLocomotionData() : nullptr;
			if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this); Sound && Profile)
			{
				Sound->PlaySFXAtLocationRandomPitch(Profile->JustDodgeSound.Get(), Character->GetActorLocation());
			}
			BroadcastDefenseMessage(EffectContext, CombatHitData, Resolution.DefenseResult);
			if (UTerTimeControlSubsystem* TimeControl = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
			{
				TimeControl->RequestSlowMotion(*DodgeSlowMotionCurve.GetRichCurveConst(), DodgeSlowMotionDuration);
			}
			PlayDefenseCameraEffect(TerCameraTags::Effect_FOV_Player_Slow);
		}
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

	Super::HandleDamageResolved(EffectContext, CombatHitData, Resolution);
	if (Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard
		&& !Resolution.bKilled && !Resolution.bArmorDepleted && !Resolution.bPoiseBroken)
	{
		if (UTerTimeControlSubsystem* TimeControl = GetWorld()->GetSubsystem<UTerTimeControlSubsystem>())
		{
			TimeControl->RequestSlowMotion(*PerfectGuardSlowMotionCurve.GetRichCurveConst(), PerfectGuardSlowMotionDuration);
		}
		PlayDefenseCameraEffect(TerCameraTags::Effect_FOV_Player_PerfectGuard);
	}
	else if (Resolution.DefenseResult == ETerDamageDefenseResult::Guarded)
	{
		PlayDefenseCameraEffect(TerCameraTags::Effect_Shake_Player_Hit_Guard);
	}
	else if (Resolution.DefenseResult == ETerDamageDefenseResult::None
		&& (Resolution.HealthDamage > 0.0f || Resolution.RegenerativeArmorDamage > 0.0f))
	{
		PlayDefenseCameraEffect(TerCameraTags::Effect_Shake_Player_Hit);
	}
}

void UTerPlayerCombatComponent::PlayDefenseCameraEffect(FGameplayTag EffectTag)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsLocallyControlled() || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}
	FTerCameraPlayEffectMessage Message;
	Message.Instigator = Pawn;
	Message.EffectTag = EffectTag;
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerCameraTags::Message_Effect_Play, Message);
}

void UTerPlayerCombatComponent::EnterDeath(const FVector& AttackDirection)
{
	EndDodgeInvulnerability();
	ClearArmorRecoveryTimers();
	Super::EnterDeath(AttackDirection);
}

void UTerPlayerCombatComponent::ClearOwnedStateTags()
{
	Super::ClearOwnedStateTags();
	if (UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_PerfectGuard, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_DodgeInvulnerable, 0);
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_GuardRecovery, 0);
	}
}

void UTerPlayerCombatComponent::BeginDodgeInvulnerability(const float DashDuration, const float StartRatio, const float EndRatio)
{
	EndDodgeInvulnerability();
	bDodgeSucceeded = false;
	UWorld* World = GetWorld();
	if (!World || !FMath::IsFinite(DashDuration) || DashDuration <= 0.0f
		|| !FMath::IsFinite(StartRatio) || !FMath::IsFinite(EndRatio))
	{
		return;
	}

	const float Start = FMath::Clamp(StartRatio, 0.0f, 1.0f);
	const float End = FMath::Clamp(EndRatio, 0.0f, 1.0f);
	if (End <= Start)
	{
		return;
	}

	DodgeInvulnerabilityEndTime = World->GetTimeSeconds() + DashDuration * End;
	const float StartDelay = DashDuration * Start;
	if (StartDelay > 0.0f)
	{
		World->GetTimerManager().SetTimer(DodgeInvulnerabilityTimerHandle, this,
			&ThisClass::OpenDodgeInvulnerabilityWindow, StartDelay, false);
	}
	else
	{
		OpenDodgeInvulnerabilityWindow();
	}
}

void UTerPlayerCombatComponent::OpenDodgeInvulnerabilityWindow()
{
	UWorld* World = GetWorld();
	const float RemainingTime = World ? static_cast<float>(DodgeInvulnerabilityEndTime - World->GetTimeSeconds()) : 0.0f;
	if (RemainingTime <= 0.0f)
	{
		EndDodgeInvulnerability();
		return;
	}

	DodgeInvulnerabilityHandle = AddStateWindow(TerCombatGameplayTags::State_DodgeInvulnerable);
	if (DodgeInvulnerabilityHandle.IsValid())
	{
		World->GetTimerManager().SetTimer(DodgeInvulnerabilityTimerHandle, this,
			&ThisClass::EndDodgeInvulnerability, RemainingTime, false);
	}
}

void UTerPlayerCombatComponent::EndDodgeInvulnerability()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DodgeInvulnerabilityTimerHandle);
	}
	RemoveStateWindow(DodgeInvulnerabilityHandle);
	DodgeInvulnerabilityHandle.Invalidate();
	DodgeInvulnerabilityEndTime = 0.0;
}

bool UTerPlayerCombatComponent::IsDodgeInvulnerable() const
{
	return !IsDead() && HasStateWindow(DodgeInvulnerabilityHandle)
		&& GetWorld() && GetWorld()->GetTimeSeconds() < DodgeInvulnerabilityEndTime;
}

bool UTerPlayerCombatComponent::CanEnterGuard() const
{
	return !IsDead() && (GetActiveReaction() == ETerCombatReaction::None
		|| GetActiveReaction() == ETerCombatReaction::PoiseBrokenSmall
		|| GetActiveReaction() == ETerCombatReaction::PoiseBrokenMiddle);
}

bool UTerPlayerCombatComponent::TryInterruptReactionForGuard()
{
	if (!CanEnterGuard())
	{
		return false;
	}
	if (IsReacting())
	{
		FinishReaction();
	}
	return !IsDead() && !IsReacting();
}

void UTerPlayerCombatComponent::ScheduleArmorRecovery()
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

void UTerPlayerCombatComponent::BeginArmorRecovery()
{
	if (IsDead() || bRegenerativeArmorBroken)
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

void UTerPlayerCombatComponent::RecoverArmorTick()
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!AbilitySystem || IsDead() || bRegenerativeArmorBroken)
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

void UTerPlayerCombatComponent::RecoverBrokenArmor()
{
	UAbilitySystemComponent* AbilitySystem = GetInitializedAbilitySystem();
	if (!AbilitySystem || IsDead())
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

void UTerPlayerCombatComponent::ClearArmorRecoveryTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ArmorRecoveryDelayTimerHandle);
		World->GetTimerManager().ClearTimer(ArmorRecoveryTickTimerHandle);
		World->GetTimerManager().ClearTimer(BrokenArmorRecoveryTimerHandle);
	}
}
