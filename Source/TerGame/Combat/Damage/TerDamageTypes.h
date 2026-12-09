#pragma once

#include "Combat/Data/TerCombatReactionTypes.h"
#include "CoreMinimal.h"
#include "Combat/Damage/TerReflectableShot.h"
#include "GameplayEffectTypes.h"
#include "VFX/Hit/TerHitVFXTypes.h"
#include "TerDamageTypes.generated.h"

class UTerHitEffectProfile;

/** Defensive branch selected while resolving one damage request. */
UENUM(BlueprintType)
enum class ETerDamageDefenseResult : uint8
{
	None,
	PerfectGuard,
	Guarded,
	GuardBroken,
	Dodged
};

/** GA-owned state for one target in one trace interval; shared only by synchronous requests. */
struct TERGAME_API FTerCombatSwingTargetState
{
	float ArmorDamage = 0.0f;
	bool bHasArmorDamage = false;
	TSet<FName> AppliedArmorEntries;
};

struct FTerDroneParryAttackState;

/** Held by one multi-hit attack. A successful parry belongs to one defender and one guard press. */
struct FTerHeldParryAttackState
{
	TWeakObjectPtr<const AActor> Defender;
	uint32 GuardInputSerial = 0;
	/** This press parried the previous phase. Even an overlapping timing window cannot start the next one. */
	bool bRequiresNewPress = false;
};

/**
 * Synchronous, non-persistent specs that make up one confirmed combat hit.
 * Each spec carries the shared FTerGameplayEffectContext and its combat-hit payload.
 */
USTRUCT()
struct TERGAME_API FTerCombatHitRequest
{
	GENERATED_BODY()

	bool bUseAttackOriginForGuard = false;

	// Native, synchronous routing state; never serialized or applied as an HP/Poise effect.
	bool bArmorOnly = false;
	FGameplayEffectContextHandle ArmorHitContext;
	TSharedPtr<FTerCombatSwingTargetState> SwingTargetState;
	FTerDroneParryAttackState* DroneParryAttack = nullptr;
	FTerHeldParryAttackState* HeldParryAttack = nullptr;
	double DroneBulletInterval = 0.0;
	TOptional<FTerReflectableShot> ReflectableShot;

	UPROPERTY(Transient)
	FTerHitVFXRequest HitVFX;

	UPROPERTY(Transient)
	TObjectPtr<AActor> AttackVFXActor;

	UPROPERTY(Transient)
	FGameplayEffectSpecHandle DamageSpec;

	UPROPERTY(Transient)
	FGameplayEffectSpecHandle PoiseDamageSpec;

	UPROPERTY(Transient)
	FGameplayEffectSpecHandle KnockbackSpec;
};

/** Facts produced by the receiver after resolving one FTerCombatHitRequest. */
USTRUCT()
struct TERGAME_API FTerDamageResolution
{
	GENERATED_BODY()

	/** Additional hurtbox contact from the same swing; does not repeat the primary hit presentation. */
	UPROPERTY(Transient)
	bool bArmorOnly = false;

	UPROPERTY(Transient)
	ETerDamageDefenseResult DefenseResult = ETerDamageDefenseResult::None;

	/** 막은 쪽이 총알 반사 스킬로 이 탄을 되돌려 보냈다. 쏜 쪽은 기존 튕김 연출을 생략한다. */
	UPROPERTY(Transient)
	bool bShotReflected = false;

	/** Final amount applied to Health. */
	UPROPERTY(Transient)
	float HealthDamage = 0.0f;

	/** Final amount absorbed by the player's regenerative armor. */
	UPROPERTY(Transient)
	float RegenerativeArmorDamage = 0.0f;

	/** Snapshot before damage/counters: also true for the hit that breaks the shield. */
	UPROPERTY(Transient)
	bool bHadRegenerativeArmor = false;

	/** Final amount accepted by the Poise component after its mitigation rules. */
	UPROPERTY(Transient)
	float PoiseDamage = 0.0f;

	/** Incoming strength before guard suppression or Poise mitigation, used for guard presentation. */
	UPROPERTY(Transient)
	float IncomingPoiseDamage = 0.0f;

	UPROPERTY(Transient)
	bool bPoiseBroken = false;

	/** How far Poise would have dropped below zero on a break; retained as diagnostic data. */
	UPROPERTY(Transient)
	float PoiseBreakOverflow = 0.0f;

	/** True when at least one applicable armor entry changed from remaining armor to fully depleted. */
	UPROPERTY(Transient)
	bool bArmorDepleted = false;

	/** 피격 당시 유효한 장갑에서 선택한 피격 VFX DA입니다. 비어 있으면 대상의 기본 설정을 사용합니다. */
	UPROPERTY(Transient)
	TObjectPtr<UTerHitEffectProfile> ArmorHitVFXProfile;

	/** D14 reaction policy may suppress a global depletion that has no entry montage. */
	UPROPERTY(Transient)
	bool bShouldReactToArmorDepletion = false;

	/** True when ArmorDepletedReactionMontages should be preferred for this one reaction. */
	UPROPERTY(Transient)
	bool bHasArmorDepletedReactionMontages = false;

	UPROPERTY(Transient)
	FTerCombatReactionMontages ArmorDepletedReactionMontages;

	/** Combat flow gives this priority over every other reaction flag. */
	UPROPERTY(Transient)
	bool bKilled = false;
};
