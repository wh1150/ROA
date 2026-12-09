#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"
#include "GameplayTagContainer.h"
#include "Combat/Damage/TerReflectableShot.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "VFX/Hit/TerHitVFXTypes.h"

class UAbilitySystemComponent;
struct FTerCombatSwingTargetState;
struct FTerDroneParryAttackState;
struct FTerHeldParryAttackState;

/** Inputs authored by one attack contact before target-side combat resolution. */
struct TERGAME_API FTerCombatHitDispatchParams
{
	UAbilitySystemComponent* SourceAbilitySystem = nullptr;
	AActor* Target = nullptr;
	const UObject* SourceObject = nullptr;
	FHitResult HitResult;
	FName HitId = NAME_None;
	FGameplayTag AttackSource;
	FVector AttackDirection = FVector::ZeroVector;
	TOptional<FVector> AttackOrigin;
	bool bCanBeGuarded = false;
	/** Compare the incoming attack direction with the guard arc, for hits that keep their direction after passing the target. */
	bool bUseAttackDirectionForGuard = false;
	/** With bCanBeGuarded, only a perfect guard blocks (heavy guard motion); a normal guard takes the full hit. */
	bool bPerfectGuardOnly = false;
	/** With bCanBeGuarded, a perfect guard counts as a normal guard (no perfect guard result or counter). */
	bool bNormalGuardOnly = false;
	/** The attack decides hit stop; the target applies it only to unblocked damaging hits. */
	bool bHitStop = false;
	/** Unspecified = Light; explicit Reaction.None suppresses only the Poise reaction. */
	FGameplayTag ReactionStage;
	bool bArmorOnly = false;
	TSharedPtr<FTerCombatSwingTargetState> SwingTargetState;
	/** Drone-only continuation state, borrowed for this synchronous dispatch. */
	FTerDroneParryAttackState* DroneParryAttack = nullptr;
	double DroneBulletInterval = 0.0;
	/** 설정되면 퍼펙트 가드한 대상이 총알 반사 스킬로 이 탄을 되돌려 보낼 수 있다. */
	TOptional<FTerReflectableShot> ReflectableShot;
	/** Borrowed for this dispatch. Only contacts sharing this attack can continue a held parry. */
	FTerHeldParryAttackState* HeldParryAttack = nullptr;
	float FixedDamage = 0.0f;
	float AttackPowerMultiplier = 0.0f;
	float PoiseDamage = 0.0f;
	ETerAttackType AttackType = ETerAttackType::Weak;
	/** Optional attack identity (e.g. Ter.Attack.Crunch.Punch) for receiver-side presentation. */
	FGameplayTag AttackTag;
	FTerHitVFXRequest HitVFX;
	AActor* AttackVFXActor = nullptr;
	/** Optional hit presentation entry captured from the attack data at contact time. */
	FGameplayTag HitScreenEffectOverride;
};

/** Builds the shared combat context and routes its transient specs to a damageable target. */
class TERGAME_API FTerCombatHitDispatcher
{
public:
	static bool Dispatch(const FTerCombatHitDispatchParams& Params);
};
