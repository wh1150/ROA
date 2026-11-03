#pragma once

#include "Boss/TerBossBaseCharacter.h"
#include "TerCrunchBossCharacter.generated.h"

class UAIHurtboxComponent;
class UPhysicalAnimationComponent;
class UTerFluidInteractionComponent;
class UMaterialInstanceDynamic;
class UAnimMontage;
class UNiagaraComponent;
class UTerDamageVFXComponent;
class UAudioComponent;
class UTerCrunchIntroComponent;

// BP_Boss_Crunch에서 Crunch 메시, AnimBP, 패턴 데이터와 초기 수치를 설정한다.
// 피격 박스의 시작 위치/크기는 Crunch에 맞추고, BP에서 모션에 맞게 조절한다.
UCLASS(Blueprintable)
class TERGAME_API ACrunchBossCharacter : public ABossBaseCharacter
{
	GENERATED_BODY()

public:
	ACrunchBossCharacter();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	virtual void OnCombatStateChanged(bool bInCombat) override;
	bool TryStartCombatIntro(AActor* Target) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|Combat")
	TArray<TObjectPtr<UAIHurtboxComponent>> Hurtboxes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|Hit Feedback")
	TObjectPtr<UPhysicalAnimationComponent> HitPhysicalAnimation;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|VFX")
	TObjectPtr<UTerFluidInteractionComponent> FluidInteraction;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|VFX")
	TObjectPtr<UTerDamageVFXComponent> DamageVFX;

	// Checked when an attack's flame notify starts; Niagara owns the visual envelope.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss|VFX|Flame Punch")
	bool bEnableFlamePunch = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Boss|VFX|Flame Punch", meta=(ClampMin="0.0", ClampMax="1.0"))
	float FlamePunchHealthThreshold = 0.5f;

	UFUNCTION(BlueprintPure, Category="Boss|VFX|Flame Punch")
	bool IsFlamePunchActive() const;

	UPROPERTY(EditDefaultsOnly, Category="Boss|VFX", meta=(ClampMin="0.0", Units="s"))
	float ArmGlowFadeDuration = 0.4f;

	UPROPERTY(EditDefaultsOnly, Category="Boss|VFX", meta=(ClampMin="0.0", Units="s"))
	float GroggyGlowFadeOutDuration = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category="Boss|VFX", meta=(ClampMin="0.0", Units="s"))
	float GroggyGlowFadeInDuration = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="Boss|Sound", meta=(ClampMin="0.0", Units="s"))
	float EngineLoopCrossfadeDuration = 0.3f;

	// Individual attachments can be adjusted on Crunch without changing the reusable systems.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|VFX|Groggy")
	TArray<TObjectPtr<UNiagaraComponent>> GroggyEffects;

	// 팔다리 공통 값. 기존 BP에 저장한 튜닝값을 유지하기 위해 프로퍼티 이름은 유지한다.
	UPROPERTY(EditDefaultsOnly, Category="Boss|Hit Feedback", meta=(DisplayName="Hit Duration", ClampMin="0.01"))
	float RightArmHitDuration = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category="Boss|Hit Feedback", meta=(DisplayName="Hit Blend Weight", ClampMin="0.0", ClampMax="1.0"))
	float RightArmHitBlendWeight = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category="Boss|Hit Feedback", meta=(DisplayName="Hit Reference Damage", ClampMin="0.01"))
	float HitReferenceDamage = 15.0f;

	// 기준 피해량에서 추가할 속도 변화량(cm/s). 추가 접촉은 최초 타격의 방어구 적용 전 피해량을 쓴다.
	UPROPERTY(EditDefaultsOnly, Category="Boss|Hit Feedback", meta=(DisplayName="Hit Velocity Change At Reference Damage", ClampMin="0.0", Units="cm/s"))
	float HitVelocityChangeAtReferenceDamage = 120.0f;

	// 팔다리 블렌드에 곱할 몸통 반응 비율.
	UPROPERTY(EditDefaultsOnly, Category="Boss|Hit Feedback", meta=(ClampMin="0.0", ClampMax="1.0"))
	float TorsoHitBlendScale = 0.5f;

	// 팔다리 충격 세기에 곱할 몸통 반응 비율.
	UPROPERTY(EditDefaultsOnly, Category="Boss|Hit Feedback", meta=(ClampMin="0.0"))
	float TorsoHitVelocityScale = 0.35f;

private:
	UPROPERTY()
	TObjectPtr<UTerCrunchIntroComponent> CrunchIntro;

	UFUNCTION()
	void OnRep_ArmGlowActive();
	UFUNCTION()
	void OnRep_GroggyGlowSuppressed();
	UFUNCTION()
	void HandleGlowReaction(FTerCombatReactionResult Result, FVector AttackDirection);
	UFUNCTION()
	void HandleGlowReactionFinished(FTerCombatReactionResult Result);
	UFUNCTION()
	void HandleGlowMontageSection(UAnimMontage* Montage, FName SectionName, bool bLooped);
	void SetGroggyGlowSuppressed(bool bSuppressed);
	void UpdateArmGlow();
	void UpdateEngineLoopSound();
	void StartEngineLoopSounds(float FadeDuration = 0.0f);
	UFUNCTION()
	void HandleEngineStartSoundFinished();
	TWeakObjectPtr<UAudioComponent> EngineLoopSoundComponents[2];
	TWeakObjectPtr<UAudioComponent> EngineTransitionSoundComponents[2];
	bool bEngineSoundActive = false;
	int32 PendingEngineStartSounds = 0;
	FTimerHandle EngineLoopCrossfadeTimer;
	UPROPERTY(ReplicatedUsing=OnRep_ArmGlowActive)
	bool bArmGlowActive = false;
	UPROPERTY(ReplicatedUsing=OnRep_GroggyGlowSuppressed)
	bool bGroggyGlowSuppressed = false;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ArmGlowMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HeadGlowMaterial;
	FLinearColor HeadGlowColor = FLinearColor::Black;
	float ArmLightIntensity = 0.0f;
	double GroggyGlowStartTime = 0.0;
	float GroggyGlowStartAlpha = 1.0f;
	float GroggyGlowAlpha = 1.0f;
	FTimerHandle ArmGlowTimer;
	double ArmGlowStartTime = 0.0;
	float ArmGlowStartAlpha = 0.0f;
	float ArmGlowAlpha = 0.0f;
	float LimbHitRemaining[4] = {};
	float TorsoHitRemaining = 0.0f;
};
