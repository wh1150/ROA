#pragma once

#include "AbilitySystem/TerGameplayAbility_EquipmentScript.h"
#include "Engine/DataTable.h"
#include "NativeGameplayTags.h"
#include "TimerManager.h"
#include "TerGameplayAbility_PerfectGuardExplosion.generated.h"

class UNiagaraSystem;
class USoundBase;

namespace TerEquipmentScriptTags
{
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PerfectGuardExplosion_Armed);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Attack_PerfectGuardExplosion);
}

/** Exactly one owner key; stages with different magnitudes select separate rows through GA BP defaults. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerPerfectGuardExplosionRow : public FTableRowBase
{
	GENERATED_BODY()
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName ItemRowName;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(Categories="Ter.Item.Set"))
	FGameplayTag SetTag;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0"))
	float AttackPowerMultiplier = 0.0f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0"))
	float FixedDamage = 0.0f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0"))
	float Radius = 0.0f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0"))
	float ArmedDuration = 0.0f;

	/** Hits that explode within ArmedDuration after one perfect guard. Each Attack.Hit event (one per target) uses one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1"))
	int32 ExplosionCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0"))
	float PoiseDamage = 0.0f;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(MultiLine="true"))
	FText Description;
};

/** Content example: perfect guard arms timed, non-stacking explosions on the next ExplosionCount player hits. */
UCLASS(Blueprintable)
class TERGAME_API UTerGameplayAbility_PerfectGuardExplosion : public UTerGameplayAbility_EquipmentScript
{
	GENERATED_BODY()

public:
	UTerGameplayAbility_PerfectGuardExplosion();
	virtual bool ValidateEquipmentData(FName ItemRowName, FGameplayTag SetTag, FString& OutError) const override;
	virtual void GetEquipmentInfoRows(FName ItemRowName, FGameplayTag SetTag,
	                                  TArray<FTerItemInfoRow>& OutRows) const override;
	virtual void GetPreloadAssets(TArray<FSoftObjectPath>& OutPaths) const override;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Explosion",
		meta=(RowType="/Script/TerGame.TerPerfectGuardExplosionRow"))
	FDataTableRowHandle MagnitudeRow;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Explosion")
	bool bCanBeGuarded = true;
	
	/** Unspecified uses the existing Light default. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Explosion", meta=(Categories="Ter.Combat.Reaction"))
	FGameplayTag ReactionStage;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Presentation", meta=(AssetBundles="Equipped"))
	TSoftObjectPtr<UNiagaraSystem> ExplosionVFX;

	/** Written to the spawned system's User.Scale. The component itself always spawns at scale 1. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Presentation", meta=(ClampMin="0.0"))
	float ExplosionVFXScale = 1.0f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Presentation", meta=(AssetBundles="Equipped"))
	TSoftObjectPtr<USoundBase> ExplosionSound;

protected:
	virtual bool StartScript(FName ItemRowName, FGameplayTag SetTag) override;
	virtual void StopScript() override;
	virtual void HandleScriptEvent(FGameplayTag EventTag, const FGameplayEventData& Payload) override;

private:
	const FTerPerfectGuardExplosionRow* ResolveRow(FName ItemRowName, FGameplayTag SetTag, FString& OutError) const;
	void Arm();
	void Disarm();
	void Explode(const FVector& Location);
	
	UPROPERTY(Transient)
	FTerPerfectGuardExplosionRow Values;
	
	FTimerHandle ArmedTimer;
	double ArmedUntil = 0.0;
	/** Explosions left in the current armed window. Zero means disarmed. */
	int32 RemainingExplosions = 0;
	bool bOwnsArmedTag = false;
};
