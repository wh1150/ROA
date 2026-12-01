#pragma once

#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Character/BodyPart/TerWingTypes.h"
#include "TerWingActor.generated.h"

class UAbilitySystemComponent;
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
	ETerWingPoseTarget PoseState = ETerWingPoseTarget::Folded;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|State")
	ETerWingBodyState BodyState = ETerWingBodyState::Idle;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|State")
	ETerWingChargePhase ChargePhase = ETerWingChargePhase::None;

	// 지금 활성화된 태그 규칙(MotionData.Rules 순서, 없으면 -1)과 그 규칙의 연출 옵션.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	int32 ActiveRule = INDEX_NONE;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	FString ActiveRuleLabel;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	bool bCloseImmediately = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	bool bFastOpen = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	bool bBodyClipsBlocked = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	bool bFireOnOpen = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Input")
	bool bCharging = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Input")
	bool bDashing = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Input")
	bool bDashStarted = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Input")
	bool bChargeComplete = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|State")
	bool bHasPoseRequest = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|State")
	bool bHasBodyRequest = false;

	void NotifyBodyClipFinished(ETerWingBodyState State);
	void NotifyChargeAnimationComplete();

#if WITH_EDITOR
	/**
	 * 에디터 전용: 날개 BP의 씬 컴포넌트(칼 좌석, VFX 위치 등)를 WingMesh의 뼈(Parent Socket)에 붙인다.
	 * bFromMeshSpace면 지금 상대 변환을 날개 메시 공간(기본 자세)으로 보고 같은 자리가 되도록 뼈 기준 값으로 바꾸고,
	 * 아니면 상대 변환을 그대로 둔다(이미 뼈 기준 값). 호출 뒤 BP를 컴파일·저장한다.
	 */
	UFUNCTION(BlueprintCallable, Category="Ter|Wing|Editor")
	static bool AttachBlueprintComponentToBone(UBlueprint* Blueprint, FName ComponentName, FName BoneName, bool bFromMeshSpace);
#endif

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 기본: 활성 태그 규칙의 목표.
	UFUNCTION(BlueprintNativeEvent, Category="Ter|Wing|State")
	ETerWingPoseTarget EvaluatePoseState() const;
	virtual ETerWingPoseTarget EvaluatePoseState_Implementation() const;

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
	/** 태그가 바뀐 뒤에만 규칙과 몸 동작 입력을 다시 판정한다. */
	void EvaluateTags(const UTerWingMotionData& Data);
	void UpdateStateMachine(const UTerWingMurielAnimInstance& Anim);
	void SetPoseState(ETerWingPoseTarget State);
	void SetBodyState(ETerWingBodyState State);
	void UpdateChargePhase();

	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;
	TWeakObjectPtr<const UTerWingMotionData> BoundData;
	TArray<TPair<FGameplayTag, FDelegateHandle>> TagHandles;
	bool bTagsDirty = true;
	ETerWingPoseTarget RulePoseTarget = ETerWingPoseTarget::Folded;
	bool bChargeTag = false;
	bool bDashTag = false;
	bool bChargeCompleteTag = false;
	bool bUseChargeCompleteTag = false;

	ETerWingPoseTarget RequestedPoseState = ETerWingPoseTarget::Folded;
	ETerWingBodyState RequestedBodyState = ETerWingBodyState::Idle;
	bool bPreviousDash = false;
	bool bChargeAnimationComplete = false;
	bool bRequestedChargeComplete = false;
	bool bDebugChargeComplete = false;
	bool bStateInitialized = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Wing", meta=(AllowPrivateAccess="true"))
	TObjectPtr<USkeletalMeshComponent> WingMesh;
};
