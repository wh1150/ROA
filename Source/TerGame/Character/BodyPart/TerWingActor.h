#pragma once

#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Character/BodyPart/TerWingTypes.h"
#include "TerWingActor.generated.h"

class UAbilitySystemComponent;
class UAnimBlueprint;
class UAnimInstance;
class UAnimMontage;
class UBlueprint;
class UNiagaraComponent;
class UNiagaraSystem;
class USkeletalMeshComponent;
class UTerWingFxPointComponent;
class UTerWingMotionData;
class UTerWingMurielAnimInstance;

/** 불러 둔 VFX 태그 하나의 효과(MotionData Vfx 표에서): 전체 / 큰 블레이드 / 작은 블레이드. */
USTRUCT()
struct FTerWingLoadedVfx
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> All;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> Large;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> Small;
};

/**
 * 날개 파츠 액터(뮤리엘 날개). 플레이어 ASC 태그로 MotionData 규칙을 판정해
 * - 기본 층 목표(PoseState, ABP 상태 머신이 루프로 표현),
 * - 규칙의 몽타주(진입 1회, 태그가 모두 떨어지면 Blend Out),
 * - 규칙의 VFX(그 태그가 정확히 있는 동안만)와 몽타주 노티파이 VFX(그 몽타주가 재생되는 동안만)를 정한다.
 */
UCLASS()
class TERGAME_API ATerWingActor : public AActor
{
	GENERATED_BODY()

public:
	ATerWingActor();
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category="Ter|Wing")
	USkeletalMeshComponent* GetWingMesh() const { return WingMesh; }

	/** 평상시 무기 표현. Action 상태의 손 부착에는 영향을 주지 않는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Weapon")
	ETerWingWeaponStowMode WeaponStowMode = ETerWingWeaponStowMode::WingMount;

	// Requests take effect on the next actor update. Clear to resume automatic control.
	UFUNCTION(BlueprintCallable, Category="Ter|Wing|State")
	void RequestPoseState(ETerWingPoseTarget State);

	UFUNCTION(BlueprintCallable, Category="Ter|Wing|State")
	void ClearPoseStateRequest();

	/**
	 * VFX 태그의 효과를 블레이드(Wing Fx Point)마다 만든다. OwnerMontage가 있으면 그 몽타주가 끝나거나 끊길 때 함께 끈다
	 * (노티파이용). 없으면 1회성 효과만 쓴다(반복 효과는 꺼 줄 곳이 없다).
	 */
	UFUNCTION(BlueprintCallable, Category="Ter|Wing|VFX")
	void PlayVfx(FGameplayTag VfxTag, UAnimMontage* OwnerMontage);

	// 기본 층 목표. 펴고 접는 루프는 뮤리엘 ABP 상태 머신.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|State")
	ETerWingPoseTarget PoseState = ETerWingPoseTarget::Fold;

	// 지금 적용 중인 태그 규칙(MotionData.Rules 인덱스, 없으면 -1 = Default)과 그 규칙의 연출 옵션.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	int32 ActiveRule = INDEX_NONE;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	FString ActiveRuleTitle;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	bool bCloseImmediately = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	bool bBodyClipsBlocked = false;

	// 규칙이 재생한 몽타주(재생 중일 때만).
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|Rule")
	TObjectPtr<UAnimMontage> ActiveMontage;

	// 지금 살아 있는 날개 VFX 컴포넌트 수.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|VFX")
	int32 ActiveVfxCount = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Wing|State")
	bool bHasPoseRequest = false;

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

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Wing|State")
	void OnPoseStateEntered(ETerWingPoseTarget State);

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Wing|State")
	void OnPoseStateExited(ETerWingPoseTarget State);

private:
	/** 플레이어 ASC의 관찰 태그에 변화 이벤트를 건다. ASC나 MotionData가 바뀌면 다시 건다. */
	void BindTagEvents(const UTerWingMotionData& Data);
	void UnbindTagEvents();
	void OnObservedTagChanged(FGameplayTag Tag, int32 NewCount);
	/** 태그가 바뀐 뒤에만 규칙을 다시 판정한다. */
	void EvaluateTags(const UTerWingMotionData& Data);
	void UpdateStateMachine(const UTerWingMurielAnimInstance& Anim);
	/** 새로 적용된 규칙의 몽타주를 재생하고, 그 태그가 떨어지거나 차단되면 멈춘다. */
	void UpdateMontages(const UTerWingMotionData& Data, UAnimInstance& Anim);
	/** 규칙 VFX를 그 태그 기간에 맞춰 켜고 끄고, 끝난 몽타주의 노티파이 VFX를 끈다. */
	void UpdateVfx(const UTerWingMotionData& Data, const UAnimInstance& Anim);
	void SetPoseState(ETerWingPoseTarget State);

	bool CanSpawnVfx() const;
	void GatherFxPoints();
	void SpawnVfx(FGameplayTag VfxTag, TArray<TWeakObjectPtr<UNiagaraComponent>>& Out);
	static void StopVfx(TArray<TWeakObjectPtr<UNiagaraComponent>>& Comps);
	void DestroyAllVfx();

	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;
	TWeakObjectPtr<const UTerWingMotionData> BoundData;
	TArray<TPair<FGameplayTag, FDelegateHandle>> TagHandles;
	bool bTagsDirty = true;
	// 규칙별로 마지막에 걸리기 시작한 평가 번호(걸려 있지 않으면 0). 가장 최근 요청을 고르는 데 쓴다.
	TArray<uint64> RuleStartStamps;
	uint64 RuleStampCounter = 0;
	ETerWingPoseTarget RulePoseTarget = ETerWingPoseTarget::Fold;
	// 규칙 판정에서 활성 규칙이 바뀌었는가(다음 갱신에서 그 규칙의 몽타주를 재생).
	bool bRuleChanged = false;
	// 규칙별: 태그가 정확히(가장 하위 태그로) 있는가 = VFX 기간.
	TArray<bool> RuleExact;
	TArray<bool> RuleVfxOn;
	// 재생 중인 몽타주를 시작한 규칙의 태그. 플레이어에게 이 중 하나도(하위 태그 포함) 없으면 멈춘다.
	FGameplayTagContainer MontageTags;

	// MotionData.Rules 순서의 몽타주(태그 이벤트를 걸 때 불러 둔다).
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimMontage>> RuleMontages;
	// VFX 태그 -> 효과(태그 이벤트를 걸 때 불러 둔다).
	UPROPERTY(Transient)
	TMap<FGameplayTag, FTerWingLoadedVfx> LoadedVfx;

	struct FMontageVfx
	{
		TWeakObjectPtr<UAnimMontage> Montage;
		TArray<TWeakObjectPtr<UNiagaraComponent>> Comps;
	};
	TArray<TArray<TWeakObjectPtr<UNiagaraComponent>>> RuleVfx;  // MotionData.Rules 순서
	TArray<FMontageVfx> MontageVfx;
	TArray<TWeakObjectPtr<UTerWingFxPointComponent>> FxPoints;  // 블레이드 VFX 위치(처음 쓸 때 모음)
	bool bWarnedNoFxPoints = false;

	ETerWingPoseTarget RequestedPoseState = ETerWingPoseTarget::Fold;
	bool bStateInitialized = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Wing", meta=(AllowPrivateAccess="true"))
	TObjectPtr<USkeletalMeshComponent> WingMesh;
};
