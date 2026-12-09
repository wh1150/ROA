#pragma once

#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerComboComponent.generated.h"

class UAbilitySystemComponent;
class UTerAnimNotifyState_PlayerCanDash;
struct FHitResult;

UENUM(BlueprintType)
enum class ETerComboState : uint8
{
	Attacking,
	InputBuffer,
	ComboTransition,
	CanMove,
	ChargeInput,
	Charging,
	Charged
};

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerComboComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerComboComponent();
	static UTerComboComponent* FindActiveCombo(const AActor* Actor);

	/** Time to preserve the weak combo after CanMove. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Combo", meta=(ClampMin="0.0", Units="s"))
	float ComboGraceTime = 0.3f;

	/** Time during which strong input still resolves to a burst. Measured from CanMove like ComboGraceTime (never shorter
	 *  than it), or from a dash/guard cancel after Transition; survives movement, dash and guard, and dash adds its duration. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Combat|Combo", meta=(ClampMin="0.0", Units="s"))
	float BurstGraceTime = 0.5f;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	FGameplayTag ResolveAttack(ETerAttackInput Input) const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	bool IsAttacking() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	FGameplayTag GetActionState() const { return ActionState; }

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	FGameplayTagContainer GetActionWindows() const { return ActionWindows; }

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	virtual ETerComboState GetComboState() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	bool IsInputBufferOpen() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	virtual bool CanDash() const;

	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	int32 GetComboIndex() const { return AttackHistory.Num(); }

	/** Input of the attack started last (Weak = light, Strong = heavy); read together with IsAttacking(). */
	UFUNCTION(BlueprintPure, Category="Combat|Combo")
	ETerAttackInput GetCurrentAttackInput() const { return CurrentAttackInput; }

	FGameplayAbilitySpecHandle GetPendingAbility() const { return PendingAbility; }

	UFUNCTION(BlueprintCallable, Category="Combat|Combo")
	virtual void ResetCombo();

	void BeginAttack(ETerAttackInput AttackInput, bool bAirAttack = false);
	// 지금 공격의 태그(Ter.Item.Equipment.*, 공격 어빌리티가 정함). 공격 상태인 동안 세부 태그로 플레이어에게 붙는다.
	// 버스트 추가타면 "<공격 태그>.FollowUp"(정의돼 있을 때)도 함께 붙는다.
	void SetCurrentAttackTag(const FGameplayTag& AttackTag, bool bFollowUp = false);
	void EndAirCombo();
	virtual FGameplayAbilitySpecHandle FinishAttack(bool bWasCancelled);
	void QueueAttack(FGameplayAbilitySpecHandle AbilityHandle);
	void OpenInputBuffer();
	virtual void OpenTransition();
	virtual void EnterCanMove();
	void OpenDash();
	void BeginDashWindow(const UTerAnimNotifyState_PlayerCanDash* Source);
	void EndDashWindow(const UTerAnimNotifyState_PlayerCanDash* Source);

	UFUNCTION(BlueprintCallable, Category="Combat|Combo")
	virtual bool RequestMovement();
	virtual bool RequestDash();
	/** Guard cancels attacks in the same windows as dash. */
	virtual bool RequestGuard();

	FSimpleMulticastDelegate OnTransitionReady;
	FSimpleMulticastDelegate OnCanMove;
	FSimpleMulticastDelegate OnMovementRequested;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnComboGraceExpired();
	// 버스트 유예까지 끝났을 때: 기존 콤보 유예 만료 처리(기록 초기화)를 한다.
	virtual void OnBurstGraceExpired();
	// 약공 콤보만 끝났고 버스트 유예가 남은 상태에서 약공을 새로 시작할 때 기록을 비운다.
	virtual void RestartWeakCombo();
	// 콤보 유예 또는 버스트 유예 중인지.
	bool IsComboGraceActive() const;
	bool IsBurstGraceActive() const;
	void SetActionState(FGameplayTag State, const FGameplayTagContainer& Windows);
	// 행동 상태의 세부 태그(강공 등). 바뀌면 RefreshActionDetailTags로 ASC에 반영한다.
	virtual void GetActionDetailTags(FGameplayTagContainer& OutTags) const;
	void RefreshActionDetailTags();
	TArray<ETerAttackInput> AttackHistory;
	ETerAttackInput CurrentAttackInput = ETerAttackInput::Weak;
	FGameplayTag CurrentAttackTag;
	FGameplayTag CurrentFollowUpTag;
	bool bCurrentAttackAirborne = false;

private:
	UFUNCTION()
	void OnLanded(const FHitResult& Hit);

	UPROPERTY(VisibleInstanceOnly, Category="Combat|Combo")
	FGameplayTag ActionState;

	UPROPERTY(VisibleInstanceOnly, Category="Combat|Combo")
	FGameplayTagContainer ActionWindows;

	void UpdateDashWindow();
	// 약공 콤보만 끊고 버스트 기록은 남긴다.
	void ExpireWeakCombo();
	FTimerHandle ComboGraceTimer;
	FTimerHandle BurstGraceTimer;
	// 약공 콤보 유예가 끝났지만 버스트 유예가 남아 있다(약공은 1타부터, 강공은 버스트).
	bool bWeakComboExpired = false;
	// 플레이어의 이동/대시/가드 요청으로 공격이 취소되는 중이다.
	bool bPlayerCancelRequested = false;
	int32 NextAirAttackIndex = 0;
	
	FGameplayAbilitySpecHandle PendingAbility;
	TWeakObjectPtr<UAbilitySystemComponent> StateAbilitySystem;
	FGameplayTagContainer AppliedDetailTags;
	TSet<const UTerAnimNotifyState_PlayerCanDash*> ActiveDashWindows;
	bool bDashAllowedUntilAttackEnd = false;
};
