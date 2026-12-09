#pragma once

#include "GameplayEffectTypes.h"
#include "Combat/Data/TerCombatReactionTypes.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerGameplayEffectContext.generated.h"

/** Optional replicated metadata that identifies an effect as one confirmed combat hit. */
USTRUCT()
struct TERGAME_API FTerCombatHitData
{
	GENERATED_BODY()

	bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess);

	void SetHitId(const FName InHitId) { HitId = InHitId; }
	FName GetHitId() const { return HitId; }

	void SetAttackSource(FGameplayTag InAttackSource) { AttackSource = InAttackSource; }
	FGameplayTag GetAttackSource() const { return AttackSource; }

	void SetAttackDirection(const FVector& InAttackDirection);
	FVector GetAttackDirection() const { return AttackDirection; }

	void SetHitStop(const bool bInHitStop) { bHitStop = bInHitStop; }
	/** The attacker's choice; the target still needs an unblocked damaging hit to stop. */
	bool ShouldHitStop() const { return bHitStop; }

	void SetCanBeGuarded(const bool bInCanBeGuarded) { bCanBeGuarded = bInCanBeGuarded; }
	bool CanBeGuarded() const { return bCanBeGuarded; }
	void SetUseAttackDirectionForGuard(const bool bUseDirection) { bUseAttackDirectionForGuard = bUseDirection; }
	bool UsesAttackDirectionForGuard() const { return bUseAttackDirectionForGuard; }

	/** A normal guard does not block this hit; only a perfect guard does (and plays the heavy guard motion). */
	void SetPerfectGuardOnly(const bool bInPerfectGuardOnly) { bPerfectGuardOnly = bInPerfectGuardOnly; }
	bool IsPerfectGuardOnly() const { return bPerfectGuardOnly; }

	/** A perfect guard is treated as a normal guard against this hit. */
	void SetNormalGuardOnly(const bool bInNormalGuardOnly) { bNormalGuardOnly = bInNormalGuardOnly; }
	bool IsNormalGuardOnly() const { return bNormalGuardOnly; }

	void SetReactionStage(FGameplayTag InStage) { ReactionStage = TerCombatReactionStages::NormalizeAttackStage(InStage); }
	FGameplayTag GetReactionStage() const { return TerCombatReactionStages::NormalizeAttackStage(ReactionStage); }
	
	UPROPERTY()
	ETerAttackType AttackType = ETerAttackType::Weak;

	/** Optional attack identity (e.g. Ter.Attack.Crunch.Punch). Empty for attacks without one. */
	UPROPERTY()
	FGameplayTag AttackTag;

	/** Optional hit presentation entry captured for this hit, independent of the current attack. */
	UPROPERTY()
	FGameplayTag HitScreenEffectOverride;

private:
	UPROPERTY()
	FGameplayTag AttackSource;

	UPROPERTY()
	FGameplayTag ReactionStage;

	UPROPERTY()
	FName HitId = NAME_None;

	UPROPERTY()
	FVector_NetQuantizeNormal AttackDirection = FVector::ZeroVector;

	UPROPERTY()
	bool bCanBeGuarded = false;

	UPROPERTY()
	bool bHitStop = false;

	UPROPERTY()
	bool bPerfectGuardOnly = false;

	UPROPERTY()
	bool bUseAttackDirectionForGuard = false;

	UPROPERTY()
	bool bNormalGuardOnly = false;
};

template<>
struct TStructOpsTypeTraits<FTerCombatHitData> : public TStructOpsTypeTraitsBase2<FTerCombatHitData>
{
	enum
	{
		WithNetSerializer = true
	};
};

/** Project-wide effect context with optional payloads for specialized gameplay flows. */
USTRUCT()
struct TERGAME_API FTerGameplayEffectContext : public FGameplayEffectContext
{
	GENERATED_BODY()

	virtual UScriptStruct* GetScriptStruct() const override;
	virtual FGameplayEffectContext* Duplicate() const override;
	virtual bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess) override;

	void SetCombatHitData(const FTerCombatHitData& InCombatHitData);
	void ClearCombatHitData();
	bool HasCombatHitData() const { return bHasCombatHitData; }
	const FTerCombatHitData* GetCombatHitData() const;

	static FTerGameplayEffectContext* Extract(FGameplayEffectContextHandle& Handle);
	static const FTerGameplayEffectContext* Extract(const FGameplayEffectContextHandle& Handle);

private:
	UPROPERTY()
	FTerCombatHitData CombatHitData;

	UPROPERTY()
	bool bHasCombatHitData = false;
};

template<>
struct TStructOpsTypeTraits<FTerGameplayEffectContext> : public TStructOpsTypeTraitsBase2<FTerGameplayEffectContext>
{
	enum
	{
		WithCopy = true,
		WithNetSerializer = true
	};
};
