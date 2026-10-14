#pragma once

#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Damage/TerDamageable.h"
#include "Boss/TerBossArmorComponent.h"
#include "Player/Component/TerLockOnTarget.h"
#include "UI/TargetInfo/TerTargetInfoProvider.h"
#include "GameplayAbilitySpec.h"
#include "Engine/DataTable.h"
#include "Engine/EngineTypes.h"
#include "TerBossBaseCharacter.generated.h"

class UTerAbilitySystemComponent;
class UTerAbilitySet;
class UBossAttributeSet;
class UBossPatternSelectorComponent;
class UBossPatternData;
class UMotionWarpingComponent;
class UAIAttackTraceComponent;
class UTerDamageReceiverComponent;
class UTerPoiseComponent;
class UMeshComponent;
class UTerTargetInfoViewModel;
struct FBossBalanceTableRow;
struct FOnAttributeChangeData;
struct FAbilityEndedData;

// 보스 한 개체의 생명주기와 GAS를 소유한다. 모델/패턴은 파생 BP에서 설정한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API ABossBaseCharacter : public ACharacter, public IAbilitySystemInterface,
	public ITerDamageable, public ITerLockOnTarget, public ITerTargetInfoProvider
{
	GENERATED_BODY()

public:
	ABossBaseCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const override;
	virtual UTerTargetInfoViewModel* CreateTargetInfoViewModel(UObject* Outer) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UTerAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UBossAttributeSet> Attributes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UBossPatternSelectorComponent> PatternSelector;

	// 점프 공격처럼 착지 지점을 타겟에 맞추는 Root Motion 패턴이 사용한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UMotionWarpingComponent> MotionWarping;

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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|UI")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|UI",
		meta=(UseComponentPicker, AllowedClasses="/Script/Engine.MeshComponent"))
	TArray<FComponentReference> TargetInfoMeshes;

	/** Optional mesh socket or bone used as the lock-on aim point. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LockOn")
	FName LockOnSocketName;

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
	void TrackAttackTarget(float TargetYaw, float DefaultTurnSpeed, float DeltaSeconds);
	bool IsPatternActive() const { return ActivePatternHandle.IsValid(); }

	UFUNCTION(BlueprintCallable, Category="Boss")
	void FinishStagger();

	UFUNCTION(BlueprintImplementableEvent, Category="Boss")
	void OnStaggerStarted();

	UFUNCTION(BlueprintImplementableEvent, Category="Boss")
	void OnBossDied();

	bool ActivatePattern(UBossPatternData* Pattern, FGameplayAbilitySpecHandle& OutHandle);
	bool WasLastPatternCancelled() const { return bLastPatternCancelled; }

private:
	UFUNCTION()
	void HandleCombatReaction(ETerCombatReaction Reaction, FVector AttackDirection);
	UFUNCTION()
	void HandleCombatReactionFinished(ETerCombatReaction Reaction);
	void OnAbilityEnded(const FAbilityEndedData& Data);
	void BeginStagger();
	void RepeatStaggerLoop();
	void Die();
	void SyncHealthHUD();
	void HandleHealthAttributeChanged(const FOnAttributeChangeData& Data);

	FDelegateHandle AbilityEndedHandle;
	FDelegateHandle HealthChangedHandle;
	FDelegateHandle MaxHealthChangedHandle;
	TArray<TWeakObjectPtr<UTerTargetInfoViewModel>> TargetInfoViewModels;
	FGameplayAbilitySpecHandle ActivePatternHandle;
	FGameplayAbilitySpecHandle ActiveStaggerHandle;
	FTimerHandle StaggerLoopTimer;
	bool bTrackingAttackTarget = false;
	bool bLastPatternCancelled = false;
	float TrackingTurnSpeed = -1.0f;
	float TrackingMaxAngle = 180.0f;
	float TrackingAngleUsed = 0.0f;

};
