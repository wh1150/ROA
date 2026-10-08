#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"

class UAbilitySystemComponent;

/** Inputs authored by one attack contact before target-side combat resolution. */
struct TERGAME_API FTerCombatHitDispatchParams
{
	UAbilitySystemComponent* SourceAbilitySystem = nullptr;
	AActor* Target = nullptr;
	FHitResult HitResult;
	FName HitId = NAME_None;
	FVector AttackDirection = FVector::ZeroVector;
	bool bCanBeGuarded = false;
	float FixedDamage = 0.0f;
	float AttackPowerMultiplier = 0.0f;
	float PoiseDamage = 0.0f;
	int32 WeakArmorDamage = 0;
	int32 StrongArmorDamage = 0;
	int32 SpecialArmorDamage = 0;
};

/** Builds the shared combat context and routes its transient specs to a damageable target. */
class TERGAME_API FTerCombatHitDispatcher
{
public:
	static bool Dispatch(const FTerCombatHitDispatchParams& Params);
};
