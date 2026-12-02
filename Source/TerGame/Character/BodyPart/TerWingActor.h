#pragma once

#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Character/BodyPart/TerWingTypes.h"
#include "TerWingActor.generated.h"

class UAbilitySystemComponent;
class UAnimInstance;
class UAnimMontage;
class UAnimBlueprint;
class UBlueprint;
class USkeletalMeshComponent;
class UTerWingMotionData;
class UTerWingMurielAnimInstance;

UCLASS()
class TERGAME_API ATerWingActor : public AActor
{
	GENERATED_BODY()

public:
	ATerWingActor();
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category="Ter|Wing")
	USkeletalMeshComponent* GetWingMesh() const { return WingMesh; }

	// Requests take effect on the next actor update. Clear to resume automatic control.
	UFUNCTION(BlueprintCallable, Category="Ter|Wing|State")
	void RequestPoseState(ETerWingPoseTarget State);

	UFUNCTION(BlueprintCallable, Category="Ter|Wing|State")
	void ClearPoseStateRequest();

	UFUNCTION(BlueprintCallable, Category="Ter|Wing|State")
	void RequestBodyState(ETerWingBodyState State);

	UFUNCTION(BlueprintCallable, Category="Ter|Wing|State")
	void ClearBodyStateRequest();

	UFUNCTION(BlueprintCallable, Category="Ter|Wing|State")
	void CompleteCharge();

	// 기본 층 목표. 펴고 접는 진행 상태는 뮤리엘 AnimInstance의 BaseState.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|State")
	ETerWingPoseTarget PoseState = ETerWingPoseTarget::Fold;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|State")
	ETerWingBodyState BodyState = ETerWingBodyState::Idle;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|State")
	ETerWingChargePhase ChargePhase = ETerWingChargePhase::None;

	// 지금 적용 중인 태그 규칙(MotionData.Rules 인덱스, 없으면 -1 = Default)과 그 규칙의 연출 옵션.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	int32 ActiveRule = INDEX_NONE;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	FString ActiveRuleTitle;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	bool bCloseImmediately = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	bool bBodyClipsBlocked = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	bool bFireOnOpen = false;

	// 규칙이 재생한 몽타주(재생 중일 때만).
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	TObjectPtr<UAnimMontage> ActiveMontage;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	bool bChargeComplete = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|State")
	bool bHasPoseRequest = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|State")
	bool bHasBodyRequest = false;

#if WITH_EDITOR
	/**
	 * 에디터 전용: 날개 BP의 씬 컴포넌트(칼 좌석, VFX 위치 등)를 WingMesh의 뼈(Parent Socket)에 붙인다.
	 * bFromMeshSpace면 지금 상대 변환을 날개 메시 공간(기본 자세)으로 보고 같은 자리가 되도록 뼈 기준 값으로 바꾸고,
	 * 아니면 상대 변환을 그대로 둔다(이미 뼈 기준 값). 호출 뒤 BP를 컴파일·저장한다.
	 */
	UFUNCTION(BlueprintCallable, Category="Ter|Wing|Editor")
	static bool AttachBlueprintComponentToBone(UBlueprint* Blueprint, FName ComponentName, FName BoneName, bool bFromMeshSpace);

	/**
	 * 에디터 전용: 날개 AnimBP 상태 머신의 From -> To 전환 조건을 "Variable이 Values 중 하나"로 만든다.
	 * Variable은 AnimBP(또는 부모 C++)의 ETerWingPoseTarget 변수 이름. 비우면 PoseTarget.
	 * 전환 그래프의 Result 외 노드는 지운다. BP를 수정 표시만 하고 컴파일·저장은 하지 않는다.
	 */
	UFUNCTION(BlueprintCallable, Category="Ter|Wing|Editor")
	static bool SetWingTransitionCondition(UAnimBlueprint* AnimBlueprint, FName StateMachine, FName FromState, FName ToState,
		FName Variable, const TArray<ETerWingPoseTarget>& Values);
#endif

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 기본: 활성 태그 규칙의 목표.
	UFUNCTION(BlueprintNativeEvent, Category="Ter|Wing|State")
	ETerWingPoseTarget EvaluatePoseState() const;
	virtual ETerWingPoseTarget EvaluatePoseState_Implementation() const;

	// 기본: 활성 규칙의 VFX 몸 동작. Transform이 끝나는 갱신 한 번은 Return(Fire).
	UFUNCTION(BlueprintNativeEvent, Category="Ter|Wing|State")
	ETerWingBodyState EvaluateBodyState() const;
	virtual ETerWingBodyState EvaluateBodyState_Implementation() const;

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Wing|State")
	void OnPoseStateEntered(ETerWingPoseTarget State);

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Wing|State")
	void OnPoseStateExited(ETerWingPoseTarget State);

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Wing|State")
	void OnBodyStateEntered(ETerWingBodyState State);

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Wing|State")
	void OnBodyStateExited(ETerWingBodyState State);

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Wing|State")
	void OnChargePhaseChanged(ETerWingChargePhase PreviousPhase, ETerWingChargePhase NewPhase);

private:
	/** 플레이어 ASC의 관찰 태그에 변화 이벤트를 건다. ASC나 MotionData가 바뀌면 다시 건다. */
	void BindTagEvents(const UTerWingMotionData& Data);
	void UnbindTagEvents();
	void OnObservedTagChanged(FGameplayTag Tag, int32 NewCount);
	/** 태그가 바뀐 뒤에만 규칙을 다시 판정한다. */
	void EvaluateTags(const UTerWingMotionData& Data);
	void UpdateStateMachine(const UTerWingMurielAnimInstance& Anim, float DeltaSeconds);
	/** 새로 적용된 규칙의 몽타주를 재생하고, 몽타주 차단 규칙이면 멈춘다. */
	void UpdateRuleMontage(UAnimInstance& Anim);
	void SetPoseState(ETerWingPoseTarget State);
	void SetBodyState(ETerWingBodyState State);
	void UpdateChargePhase();

	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;
	TWeakObjectPtr<const UTerWingMotionData> BoundData;
	TArray<TPair<FGameplayTag, FDelegateHandle>> TagHandles;
	bool bTagsDirty = true;
	// 규칙별로 마지막에 걸리기 시작한 평가 번호(걸려 있지 않으면 0). 가장 최근 요청을 고르는 데 쓴다.
	TArray<uint64> RuleStartStamps;
	uint64 RuleStampCounter = 0;
	ETerWingPoseTarget RulePoseTarget = ETerWingPoseTarget::Fold;
	bool bChargeCompleteTag = false;
	ETerWingBodyState RuleBodyState = ETerWingBodyState::Idle;
	// 규칙 판정에서 활성 규칙이 바뀌었는가(다음 갱신에서 그 규칙의 몽타주를 재생).
	bool bRuleChanged = false;
	// 재생 중인 몽타주를 시작한 규칙의 태그. 플레이어에게 이 중 하나도(하위 태그 포함) 없으면 몽타주를 멈춘다.
	FGameplayTagContainer MontageTags;

	// MotionData.Rules 순서의 몽타주(태그 이벤트를 걸 때 불러 둔다).
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimMontage>> RuleMontages;

	ETerWingPoseTarget RequestedPoseState = ETerWingPoseTarget::Fold;
	ETerWingBodyState RequestedBodyState = ETerWingBodyState::Idle;
	bool bRequestedChargeComplete = false;
	bool bDebugChargeComplete = false;
	bool bStateInitialized = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Wing", meta=(AllowPrivateAccess="true"))
	TObjectPtr<USkeletalMeshComponent> WingMesh;
};
