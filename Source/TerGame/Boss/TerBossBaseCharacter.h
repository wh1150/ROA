#pragma once

#include "GameFramework/Character.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "AbilitySystemInterface.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Damage/TerDamageable.h"
#include "Boss/TerBossArmorComponent.h"
#include "AI/Combat/TerAIHitRegionTypes.h"
#include "Player/Component/TerLockOnTarget.h"
#include "UI/TargetInfo/TerTargetInfoProvider.h"
#include "GameplayAbilitySpec.h"
#include "Engine/DataTable.h"
#include "Engine/EngineTypes.h"
#include "TerBossBaseCharacter.generated.h"

class UTerAbilitySystemComponent;
class UTerAbilitySet;
class UTerSoundCatalogComponent;
class UBossAttributeSet;
class UBossPatternSelectorComponent;
class UBossPatternData;
class UMotionWarpingComponent;
class UAIAttackTraceComponent;
class UTerDamageReceiverComponent;
class UTerPoiseComponent;
class UMeshComponent;
class UTerTargetInfoViewModel;
class UAIHurtboxComponent;
class UTerScannableComponent;
class UTerDamageVFXComponent;
class UTerHitVFXComponent;
struct FBossBalanceTableRow;
struct FAbilityEndedData;
struct FTerBossEncounterRequest;
struct FTerGameplayEffectContext;

// 보스 한 개체의 생명주기와 GAS를 소유한다. 모델/패턴은 파생 BP에서 설정한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API ABossBaseCharacter : public ACharacter, public IAbilitySystemInterface,
	public ITerDamageable, public ITerLockOnTarget, public ITerTargetInfoProvider
{
	GENERATED_BODY()

public:
	ABossBaseCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(Categories="Ter.Character.Type.Enemy"))
	FGameplayTag TargetRankTag;

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	virtual FVector GetDefaultLockOnPivotLocation() const override;
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const override;
	virtual TConstArrayView<FTerLockOnPointDefinition> GetLockOnPoints() const override { return LockOnPoints; }
	virtual bool TryGetLockOnPointLocation(FName PointId, FVector& OutLocation) const override;
	virtual UTerTargetInfoViewModel* CreateTargetInfoViewModel(UObject* Outer) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnCombatStateChanged(bool bInCombat);
	FGameplayTag GetCombatMusicTag() const;

	// --- 실제 전투 시작 때 호출한다. HUD는 라우터를 구독하며 전투 이탈 후에도 사망까지 유지한다.
	void NotifyEncounterStarted(AActor* Target);

	/** Boss-owned tag catalog; its sounds load with this boss class. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|Sound")
	TObjectPtr<UTerSoundCatalogComponent> SoundCatalogComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UTerAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UBossAttributeSet> Attributes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UBossPatternSelectorComponent> PatternSelector;

	// 점프 공격처럼 착지 지점을 타겟에 맞추는 Root Motion 패턴이 사용한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UMotionWarpingComponent> MotionWarping;

	// Boss Chase Warp 구간에서 애니메이션이 원래 이동했을 거리(메시 공간, 누적). 공격 GA가 실제 이동과 비교해
	// AnimBP 보폭 워핑 배율을 정한 뒤 0으로 되돌린다.
	float ChaseStrideAnimDistance = 0.0f;
	uint64 ChaseStrideFrame = 0;
	// Chase Warp Modifier가 이번 프레임에 계획한 이동 배율(타겟까지 남은 거리 / 애니메이션 남은 거리, Min/Max 적용).
	float ChaseWarpPlannedScale = 1.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|Combat")
	TObjectPtr<UAIAttackTraceComponent> AttackTrace;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|Combat")
	TObjectPtr<UBossArmorComponent> Armor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|Combat")
	TObjectPtr<UTerDamageReceiverComponent> DamageReceiverComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|Combat")
	TObjectPtr<UTerPoiseComponent> PoiseComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|Combat")
	TObjectPtr<UTerCombatComponent> CombatComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Scan")
	TObjectPtr<UTerScannableComponent> ScannableComponent;

	// 파생 보스 생성자에서 AddHurtbox로 채운다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|Combat")
	TArray<TObjectPtr<UAIHurtboxComponent>> Hurtboxes;

	// Profile이 비어 있으면 아무것도 하지 않는다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|VFX")
	TObjectPtr<UTerDamageVFXComponent> DamageVFX;

	/** 보스의 공격 명중 VFX 프로필을 설정하는 컴포넌트입니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|VFX")
	TObjectPtr<UTerHitVFXComponent> AttackHitVFX;

	// 전투 시작 시 재생할 BGM. 비어 있으면 재생하지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Sound", meta=(Categories="Ter.Sound"))
	FGameplayTag CombatMusicTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|UI")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|UI",
		meta=(UseComponentPicker, AllowedClasses="/Script/Engine.MeshComponent"))
	TArray<FComponentReference> TargetInfoMeshes;

	/** Optional mesh socket or bone used as the lock-on aim point. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LockOn", meta=(GetOptions="GetLockOnSocketNameOptions"))
	FName LockOnSocketName;

	/** Additional points; the existing socket/height aim point is always the default. IDs must be unique and non-None. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LockOn", meta=(TitleProperty="PointId"))
	TArray<FTerLockOnPointDefinition> LockOnPoints;

	UFUNCTION()
	TArray<FName> GetLockOnSocketNameOptions() const;

	/** Capsule half-height ratio used when LockOnSocketName is not valid. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LockOn",
		meta=(ClampMin="-1.0", ClampMax="1.0"))
	float LockOnHeightRatio = 0.6f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UTerAbilitySet> InitialAbilitySet;

	// 보스별 공통 수치는 DT의 한 행에서 읽는다. 미지정이면 기존 BP 값을 사용한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	FDataTableRowHandle BalanceRow;

	const FBossBalanceTableRow* GetBalanceValues() const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="1"))
	float InitialHealth = 1000.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="1"))
	float InitialPoise = 100.0f;

	// 이 Ability 종료 시 강인도를 복구한다. 미지정 시 BP에서 FinishStagger를 호출한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	TSubclassOf<UGameplayAbility> StaggerAbilityClass;

	// 경직 리액션 몽타주의 "Loop" 섹션을 반복할 횟수. Loop 섹션이 없는 몽타주는 그대로 재생한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="1"))
	int32 StaggerLoopCount = 2;

	UFUNCTION(BlueprintPure, Category="Boss")
	bool IsDead() const;

	UFUNCTION(BlueprintPure, Category="Boss")
	bool IsStaggered() const;

	UFUNCTION(BlueprintPure, Category="Boss")
	bool IsTrackingAttackTarget() const { return bTrackingAttackTarget; }

	UFUNCTION(BlueprintCallable, Category="Boss")
	void SetAttackTracking(bool bEnabled);

	void ConfigureAttackTracking(float TurnSpeed, float MaxAngle);
	void TrackAttackTarget(float TargetYaw, float TargetDistance, float DefaultTurnSpeed, float DeltaSeconds);
	// 조준 보정: 타겟이 보스 정면선에서 이만큼(cm, +는 오른쪽) 비켜 있도록 몸을 튼다. 한쪽 팔 타격이 타겟에 떨어지게 한다.
	// 거리에 따라 필요한 각도가 달라지므로 각도 대신 거리로 받고, 보정값은 서서히 바뀐다.
	void SetTrackingAimOffset(float LateralCm) { TrackingAimOffsetTarget = LateralCm; }
	void ResetTrackingAimOffset() { TrackingAimOffsetTarget = TrackingAimOffset = 0.0f; }
	bool IsPatternActive() const { return ActivePatternHandle.IsValid(); }

	UFUNCTION(BlueprintCallable, Category="Boss")
	void FinishStagger();

	UFUNCTION(BlueprintImplementableEvent, Category="Boss")
	void OnStaggerStarted();

	UFUNCTION(BlueprintImplementableEvent, Category="Boss")
	void OnBossDied();

	bool ActivatePattern(UBossPatternData* Pattern, FGameplayAbilitySpecHandle& OutHandle);
	// 진행 중인 패턴을 끊는다(다른 패턴을 바로 시작해야 할 때, 예: 스토커 앞다리 발악).
	void CancelActivePattern();
	bool WasLastPatternCancelled() const { return bLastPatternCancelled; }

protected:
	// 애니메이션을 따르는 부착만 사용한다. 적중 부위는 뼈 조회 없이 박스의 Region으로 반환한다.
	UAIHurtboxComponent* AddHurtbox(FName Name, EAIHitRegion Region, FName Socket, const FVector& Extent, const FVector& Offset);
	static const FTerGameplayEffectContext* GetCombatHitContext(const FTerCombatHitRequest& Request);

private:
	// --- 보스 전투 스냅샷: 이탈 후에도 유지하고 EndPlay에서 구독을 해제한다.
	void PublishEncounter();
	void HandleEncounterRequest(FGameplayTag Channel, const FTerBossEncounterRequest& Request);

	UFUNCTION()
	void HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);
	UFUNCTION()
	void HandleCombatReactionFinished(FTerCombatReactionResult Result);
	void OnAbilityEnded(const FAbilityEndedData& Data);
	void BeginStagger();
	void ClearStaggerState();
	void RepeatStaggerLoop();
	void Die();

	// 같은 휘두름에서 다른 부위(다리)가 먼저 맞고 약점 HurtBox(포탑)에 늦게 닿으면, 그 휘두름의 체력 피해를
	// 약점 배율 기준으로 채운다. 휘두름당 한 번(user 2026-12-03, 공용 리시버 대신 보스 쪽에서 처리).
	float GetWeakPointMultiplierFor(const FHitResult* Hit) const;
	void ApplyLateWeakPointDamage(const FTerCombatHitRequest& Request, float WeakPointMultiplier);
	struct FLateWeakPointSwing
	{
		TWeakPtr<FTerCombatSwingTargetState> Swing;
		float HealthDamage = 0.0f;
		bool bWeakPointHit = false;
	};
	TArray<FLateWeakPointSwing> LateWeakPointSwings;

	FGameplayMessageListenerHandle EncounterRequestListener;
	TWeakObjectPtr<APlayerController> EncounterPlayer;
	FDelegateHandle AbilityEndedHandle;
	FGameplayAbilitySpecHandle ActivePatternHandle;
	FGameplayAbilitySpecHandle ActiveStaggerHandle;
	FTimerHandle StaggerLoopTimer;
	uint64 StaggerSerial = 0;
	bool bTrackingAttackTarget = false;
	bool bLastPatternCancelled = false;
	float TrackingTurnSpeed = -1.0f;
	float TrackingMaxAngle = 180.0f;
	float TrackingAngleUsed = 0.0f;
	float TrackingAimOffset = 0.0f;
	float TrackingAimOffsetTarget = 0.0f;
	static constexpr float TrackingAimOffsetRate = 150.0f;  // cm/s

};
