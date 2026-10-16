#pragma once

#include "Combat/Component/TerCombatComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/TimerHandle.h"
#include "TerPlayerCombatComponent.generated.h"

class USoundBase;

/** Player guard entry, dodge invulnerability, defensive slow motion, and regenerative armor recovery. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPlayerCombatComponent : public UTerCombatComponent
{
	GENERATED_BODY()

public:
	UTerPlayerCombatComponent();

	virtual void UninitializeFromAbilitySystem() override;
	virtual void HandleDamageResolved(
		const FTerGameplayEffectContext& EffectContext,
		const FTerCombatHitData& CombatHitData,
		const FTerDamageResolution& Resolution) override;

	void BeginDodgeInvulnerability(float DashDuration, float StartRatio, float EndRatio);
	void EndDodgeInvulnerability();
	bool IsDodgeInvulnerable() const;

	/** Guard may interrupt only small and middle Poise reactions. */
	bool CanEnterGuard() const;
	bool TryInterruptReactionForGuard();

protected:
	virtual void EnterDeath(const FVector& AttackDirection) override;
	virtual void ClearOwnedStateTags() override;

	/** Real-time duration. Zero disables Perfect Guard slow motion. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Perfect Guard Slow Motion", meta=(ClampMin="0.0", Units="s"))
	float PerfectGuardSlowMotionDuration = 0.35f;

	/** X: normalized progress (0-1). Y: multiplier of the original world dilation (clamped to 0.01-1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Perfect Guard Slow Motion")
	FRuntimeFloatCurve PerfectGuardSlowMotionCurve;

	/** Real-time duration. Zero disables successful dodge slow motion. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Dodge Slow Motion", meta=(ClampMin="0.0", Units="s"))
	float DodgeSlowMotionDuration = 0.35f;

	/** X: normalized progress (0-1). Y: multiplier of the original world dilation (clamped to 0.01-1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Dodge Slow Motion")
	FRuntimeFloatCurve DodgeSlowMotionCurve;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float ArmorRecoveryDelay = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float ArmorRecoveryRatePerSecond = 0.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.01"))
	float ArmorRecoveryTickInterval = 0.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0"))
	float BrokenArmorRecoveryDelay = 5.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Combat|Regenerative Armor", meta=(ClampMin="0.0", ClampMax="1.0"))
	float BrokenArmorRecoveryRatio = 0.25f;

private:
	UFUNCTION()
	void HandleHitReactionSound(ETerCombatReaction Reaction, FVector AttackDirection);

	void PlayDefenseCameraEffect(FGameplayTag EffectTag);
	void OpenDodgeInvulnerabilityWindow();
	void ScheduleArmorRecovery();
	void BeginArmorRecovery();
	void RecoverArmorTick();
	void RecoverBrokenArmor();
	void ClearArmorRecoveryTimers();

	bool bRegenerativeArmorBroken = false;
	bool bDodgeSucceeded = false;
	TWeakObjectPtr<USoundBase> LastHitSound;
	FGuid DodgeInvulnerabilityHandle;
	double DodgeInvulnerabilityEndTime = 0.0;
	FTimerHandle DodgeInvulnerabilityTimerHandle;
	FTimerHandle ArmorRecoveryDelayTimerHandle;
	FTimerHandle ArmorRecoveryTickTimerHandle;
	FTimerHandle BrokenArmorRecoveryTimerHandle;
};
