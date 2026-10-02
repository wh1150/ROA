#pragma once

#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "GameplayAbilitySpec.h"
#include "BossBaseCharacter.generated.h"

class UTerAbilitySystemComponent;
class UTerAbilitySet;
class UBossAttributeSet;
class UBossPatternSelectorComponent;
class UBossPatternData;
class UMotionWarpingComponent;
struct FOnAttributeChangeData;
struct FAbilityEndedData;

// 보스 한 개체의 생명주기와 GAS를 소유한다. 모델/패턴은 파생 BP에서 설정한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API ABossBaseCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ABossBaseCharacter();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	TObjectPtr<UTerAbilitySet> InitialAbilitySet;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="1"))
	float InitialHealth = 1000.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss", meta=(ClampMin="1"))
	float InitialPoise = 100.0f;

	// 이 Ability 종료 시 강인도를 복구한다. 미지정 시 BP에서 FinishStagger를 호출한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss")
	TSubclassOf<UGameplayAbility> StaggerAbilityClass;

	UFUNCTION(BlueprintPure, Category="Boss")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintPure, Category="Boss")
	bool IsStaggered() const { return bStaggered; }

	UFUNCTION(BlueprintPure, Category="Boss")
	bool IsTrackingAttackTarget() const { return bTrackingAttackTarget; }

	UFUNCTION(BlueprintCallable, Category="Boss")
	void SetAttackTracking(bool bEnabled) { bTrackingAttackTarget = bEnabled; }

	UFUNCTION(BlueprintCallable, Category="Boss")
	void FinishStagger();

	UFUNCTION(BlueprintImplementableEvent, Category="Boss")
	void OnStaggerStarted();

	UFUNCTION(BlueprintImplementableEvent, Category="Boss")
	void OnBossDied();

	bool ActivatePattern(UBossPatternData* Pattern, FGameplayAbilitySpecHandle& OutHandle);
	bool WasLastPatternCancelled() const { return bLastPatternCancelled; }

private:
	void OnHealthChanged(const FOnAttributeChangeData& Data);
	void OnPoiseChanged(const FOnAttributeChangeData& Data);
	void OnAbilityEnded(const FAbilityEndedData& Data);
	void BeginStagger();
	void Die();

	FDelegateHandle HealthChangedHandle;
	FDelegateHandle PoiseChangedHandle;
	FDelegateHandle AbilityEndedHandle;
	FGameplayAbilitySpecHandle ActivePatternHandle;
	FGameplayAbilitySpecHandle ActiveStaggerHandle;
	bool bDead = false;
	bool bStaggered = false;
	bool bTrackingAttackTarget = false;
	bool bLastPatternCancelled = false;
};
