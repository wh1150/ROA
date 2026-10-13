#pragma once

#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Damage/TerDamageable.h"
#include "Boss/TerBossArmorComponent.h"
#include "GameplayAbilitySpec.h"
#include "Engine/DataTable.h"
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
class UTerTargetInfoComponent;
struct FBossBalanceTableRow;
struct FOnAttributeChangeData;
struct FAbilityEndedData;

// 보스 한 개체의 생명주기와 GAS를 소유한다. 모델/패턴은 파생 BP에서 설정한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API ABossBaseCharacter : public ACharacter, public IAbilitySystemInterface, public ITerDamageable
{
	GENERATED_BODY()

public:
	ABossBaseCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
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

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Boss|UI")
	TObjectPtr<UTerTargetInfoComponent> TargetInfo;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UTerAbilitySet> InitialAbilitySet;

	/** 장갑 HUD에 반영할 Armor List 인덱스입니다. -1이면 첫 번째 장갑을 사용합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|UI", meta=(ClampMin="-1"))
	int32 ArmorHUDBindingIndex = INDEX_NONE;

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
	UFUNCTION()
	void HandleArmorChanged(EBossArmorType ArmorType, int32 Remaining);

	void OnAbilityEnded(const FAbilityEndedData& Data);
	void BeginStagger();
	void RepeatStaggerLoop();
	void Die();
	void SyncArmorHUD();
	void SyncHealthHUD();
	void HandleHealthAttributeChanged(const FOnAttributeChangeData& Data);
	int32 GetArmorHUDBindingIndex() const;

	FDelegateHandle AbilityEndedHandle;
	FDelegateHandle HealthChangedHandle;
	FDelegateHandle MaxHealthChangedHandle;
	FGameplayAbilitySpecHandle ActivePatternHandle;
	FGameplayAbilitySpecHandle ActiveStaggerHandle;
	FTimerHandle StaggerLoopTimer;
	bool bTrackingAttackTarget = false;
	bool bLastPatternCancelled = false;
	float TrackingTurnSpeed = -1.0f;
	float TrackingMaxAngle = 180.0f;
	float TrackingAngleUsed = 0.0f;

};
