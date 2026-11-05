#pragma once

#include "Combat/Data/TerCombatReactionTypes.h"
#include "CoreMinimal.h"
#include "GameplayEffectTypes.h"
#include "TerDamageTypes.generated.h"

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

/**
 * Synchronous, non-persistent specs that make up one confirmed combat hit.
 * Each spec carries the shared FTerGameplayEffectContext and its combat-hit payload.
 */
USTRUCT()
struct TERGAME_API FTerCombatHitRequest
{
	GENERATED_BODY()

	// Native, synchronous routing state; never serialized or applied as an HP/Poise effect.
	bool bArmorOnly = false;
	FGameplayEffectContextHandle ArmorHitContext;
	TSharedPtr<FTerCombatSwingTargetState> SwingTargetState;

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
