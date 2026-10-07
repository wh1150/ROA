#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "GameplayEffectTypes.h"
#include "TerDamageTypes.generated.h"

class AActor;

/** Defensive branch selected while resolving one damage request. */
UENUM()
enum class ETerDamageDefenseResult : uint8
{
	None,
	PerfectGuard,
	Guarded,
	GuardBroken
};

/**
 * Synchronous, non-persistent input for one damage request.
 * The source builds the GameplayEffect specs; the receiver decides whether and how to apply them.
 */
USTRUCT()
struct TERGAME_API FTerDamageContext
{
	GENERATED_BODY()

	/** Actor responsible for the attack. Does not keep the source alive. */
	UPROPERTY(Transient)
	TWeakObjectPtr<AActor> SourceActor;

	UPROPERTY(Transient)
	FHitResult HitResult;

	/** Identifies the active hit interval that produced this request. */
	UPROPERTY(Transient)
	FName HitId = NAME_None;

	/** Authored attack direction transformed into world space. Zero means unspecified. */
	UPROPERTY(Transient)
	FVector AttackDirection = FVector::ZeroVector;

	UPROPERTY(Transient)
	bool bCanBeGuarded = false;

	UPROPERTY(Transient)
	FGameplayEffectSpecHandle DamageSpec;

	UPROPERTY(Transient)
	FGameplayEffectSpecHandle PoiseDamageSpec;

	UPROPERTY(Transient)
	FGameplayEffectSpecHandle ArmorDamageSpec;

	UPROPERTY(Transient)
	FGameplayEffectSpecHandle KnockbackSpec;
};

/** Facts produced by the receiver after resolving one FTerDamageContext. */
USTRUCT()
struct TERGAME_API FTerDamageResolution
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	ETerDamageDefenseResult DefenseResult = ETerDamageDefenseResult::None;

	/** Final amount applied to Health. */
	UPROPERTY(Transient)
	float HealthDamage = 0.0f;

	/** Final amount absorbed by the player's regenerative armor. */
	UPROPERTY(Transient)
	float RegenerativeArmorDamage = 0.0f;

	/** Final amount accepted by the Poise component after its mitigation rules. */
	UPROPERTY(Transient)
	float PoiseDamage = 0.0f;

	UPROPERTY(Transient)
	bool bPoiseBroken = false;

	/** True when all monster armor types are depleted by this resolution. */
	UPROPERTY(Transient)
	bool bArmorDepleted = false;

	/** Combat flow gives this priority over every other reaction flag. */
	UPROPERTY(Transient)
	bool bKilled = false;
};
