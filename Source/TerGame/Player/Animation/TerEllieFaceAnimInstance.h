#pragma once

#include "Animation/AnimInstance.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerEllieFaceAnimInstance.generated.h"

class UAnimMontage;
class UTerDamageReceiverComponent;
struct FTerDamageResolution;
struct FTerCombatHitData;
struct FTerGameplayEffectContext;
struct FTerPlayerAttackStartedMessage;

/** 얼굴 표정 하나: DefaultSlot에 재생할 커브 전용 additive 몽타주와 우선순위. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEllieFaceExpression
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Expression")
	TObjectPtr<UAnimMontage> Montage = nullptr;

	/** 재생 중인 표정보다 낮으면 무시, 같거나 높으면 교체(같은 몽타주면 RestartTime으로 되감기). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Expression")
	int32 Priority = 0;

	/** 같은 몽타주가 재생 중일 때 다시 요청되면 이 위치(초)로 되감는다. 클립이 최대 강도인 구간 안이어야 튐이 없다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Expression", meta=(ClampMin="0.0"))
	float RestartTime = 0.f;

	/** 재생 중 자동 깜빡임을 멈춘다(진행 중인 깜빡임도 취소). 눈을 거의 감은 표정용. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Expression")
	bool bSuppressBlink = false;
};

/**
 * 엘리 머리(EllieHead) 애님 인스턴스 (2026-12-08). ABP_Ellie_HeadFace의 부모 클래스.
 * - 몸(부모 컴포넌트) 포즈를 Copy Pose From Mesh로 따라가고, 부모 다음에 틱하도록 틱 선행 조건을 건다(ABP_Ellie_PartFollow와 같음).
 * - 자동 눈 깜빡임: BlinkAlpha(0..1)를 만든다. ABP의 Modify Curve(Blend, eyeBlinkLeft/Right = 1, Alpha = BlinkAlpha)가
 *   표정 포즈의 눈 값과 1 사이를 섞는다(0 = 표정 그대로, 1 = 완전히 감음).
 *   BlinkShape가 있으면(사용자 iPad 테이크에서 뽑은 실제 깜빡임, Ellie_Tool_FaceBlinkFromTake.py) 그 모양을 따라가고,
 *   같이 움직이는 근육(눈썹 등)은 BlinkMuscleAlpha로 ABP의 Modify Curve(Add)를 움직인다. 비어 있으면 예전 단계식 깜빡임.
 * - 표정(3단계): 공격 시작 메시지(Ter.Player.Message.AttackStarted), 피격 반응(UTerCombatComponent::OnReactionRequested),
 *   반응 없는 피해(UTerDamageReceiverComponent::OnCombatResolved)를 듣고 AM_EllieFace_* 몽타주를 DefaultSlot에 재생한다.
 *   우선순위: 큰 피격 > 작은 피격·가드 > 공격. 전투 코드는 고치지 않고 듣기만 한다(권한 있는 쪽에서만 신호가 온다).
 */
UCLASS(Transient, Blueprintable)
class TERGAME_API UTerEllieFaceAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	UTerEllieFaceAnimInstance();

	/** 0 = 뜸, 1 = 감음. AnimGraph의 Modify Curve Alpha에 연결된다. */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Blink")
	float BlinkAlpha = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Blink")
	bool bAutoBlink = true;

	/** 깜빡임 사이 대기 시간(초, 눈을 다 뜬 뒤부터 다음 깜빡임 시작까지) 무작위 범위. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Blink", meta=(ClampMin="0.1"))
	float BlinkIntervalMin = 2.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Blink", meta=(ClampMin="0.1"))
	float BlinkIntervalMax = 5.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Blink", meta=(ClampMin="0.01"))
	float BlinkCloseTime = 0.06f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Blink", meta=(ClampMin="0.0"))
	float BlinkHoldTime = 0.04f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Blink", meta=(ClampMin="0.01"))
	float BlinkOpenTime = 0.12f;

	/** 한 번 깜빡인 뒤 바로 한 번 더 깜빡일 확률(연속 세 번은 없음). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Blink", meta=(ClampMin="0.0", ClampMax="1.0"))
	float DoubleBlinkChance = 0.15f;

	/** 두 번 깜빡일 때 사이 대기 시간(초). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Blink", meta=(ClampMin="0.0"))
	float DoubleBlinkGap = 0.12f;

	/** (기록된 깜빡임) 눈꺼풀 알파 0..1, BlinkShapeRate Hz 균일 샘플, 처음과 끝은 0. 3개 이상이면 위 Close/Hold/Open과
	 *  DoubleBlinkGap 대신 이 모양을 쓴다. Ellie_Tool_FaceBlinkFromTake.py가 사용자의 테이크에서 만든다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Face|Blink|Shape")
	TArray<float> BlinkShape;

	/** (기록된 깜빡임) 같이 움직이는 근육의 공통 모양 0..1(최대 1). ABP Modify Curve(Add)의 Alpha = 이 값 x (1 - 표정 몽타주 가중치). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Face|Blink|Shape")
	TArray<float> BlinkMuscleShape;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Face|Blink|Shape", meta=(ClampMin="1.0"))
	float BlinkShapeRate = 60.f;

	/** (기록된 깜빡임) 두 번 깜빡일 때 첫 깜빡임 시작부터 두 번째 시작까지(초). 겹치는 동안은 두 모양 중 큰 값. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Face|Blink|Shape", meta=(ClampMin="0.0"))
	float DoubleBlinkStartDelay = 0.35f;

	/** 깜빡임과 같이 움직이는 근육 Modify Curve(Add)의 Alpha. 표정 몽타주 중에는 그만큼 줄어든다. */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Blink")
	float BlinkMuscleAlpha = 0.f;

	/** 디버그: 기록된 깜빡임 진행 시간(초, 첫/두 번째), 쉬는 중 -1. 두 번째가 예약됐는지. */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Blink|Debug")
	float BlinkTime = -1.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Blink|Debug")
	float BlinkTime2 = -1.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Blink|Debug")
	bool bDoubleBlinkPending = false;

	/** 디버그·검사용: 다음 (기록된 모양) 깜빡임을 두 번 깜빡임으로 만든다. */
	UFUNCTION(BlueprintCallable, Category="Face|Blink")
	void ForceNextDoubleBlink();

	/** 디버그·미리보기용: 0 이상이면 매 프레임 BlinkAlpha = 이 값(자동 깜빡임 무시). 기본 -1 = 꺼짐. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="Face|Blink")
	float BlinkOverride = -1.f;

	/** 지금 깜빡이고 있지 않으면 바로 한 번 깜빡인다. */
	UFUNCTION(BlueprintCallable, Category="Face|Blink")
	void TriggerBlink();

	/** true면 진행 중인 깜빡임만 마치고 자동 깜빡임을 멈춘다(사용자 플래그, 표정·사망 억제와 별개). */
	UFUNCTION(BlueprintCallable, Category="Face|Blink")
	void SetBlinkSuppressed(bool bSuppressed);

	/** 0..1 = 그 값으로 고정, 음수 = 고정 해제. */
	UFUNCTION(BlueprintCallable, Category="Face|Blink")
	void SetBlinkOverride(float Value);

	// ---- 표정 (3단계) ----

	/** false면 공격·피격 신호를 무시한다(직접 호출 PlayExpression/Notify*는 동작). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Expression")
	bool bAutoExpressions = true;

	/** 약공격(Weak). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Expression")
	FTerEllieFaceExpression AttackFocus;

	/** 강공격·버스트(Strong/Burst). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Expression")
	FTerEllieFaceExpression AttackShout;

	/** 작은 피격(PoiseBroken Light/Medium, 반응 없는 피해). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Expression")
	FTerEllieFaceExpression HitLight;

	/** 큰 피격(PoiseBroken Large/Falldown, GuardBroken, ArmorDepleted, Death). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Expression")
	FTerEllieFaceExpression HitHeavy;

	/** 가드로 막음(GuardHit). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Expression")
	FTerEllieFaceExpression GuardHit;

	/** 사망 시 HitHeavy를 이 위치(초)에서 멈춰 둔다(눈을 거의 감은 채). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Face|Expression", meta=(ClampMin="0.0"))
	float DeathHoldTime = 0.4f;

	/** 우선순위 규칙대로 표정을 재생한다. 실제로 재생(또는 되감기)했으면 true. */
	UFUNCTION(BlueprintCallable, Category="Face|Expression")
	bool PlayExpression(const FTerEllieFaceExpression& Expression);

	/** 공격 시작 신호와 같은 처리(Weak -> AttackFocus, Strong/Burst -> AttackShout). */
	UFUNCTION(BlueprintCallable, Category="Face|Expression")
	bool NotifyAttackStarted(ETerAttackType AttackType);

	/** 피격 반응 신호와 같은 처리. */
	UFUNCTION(BlueprintCallable, Category="Face|Expression")
	bool NotifyHitReaction(ETerCombatReaction Reaction, FGameplayTag ReactionStage);

	// ---- 디버그 읽기 (PIE 검증용) ----

	/** 마지막 표정 요청의 출처: AttackMessage / Reaction / Damage / Call. */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Expression|Debug")
	FName LastRequestSource;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Expression|Debug")
	bool bLastRequestAccepted = false;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Expression|Debug")
	ETerAttackType LastAttackType = ETerAttackType::Weak;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Expression|Debug")
	ETerCombatReaction LastReaction = ETerCombatReaction::None;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Expression|Debug")
	FGameplayTag LastReactionStage;

	/** 실제 피격 하나당 1 증가(반응 신호 또는 반응 없는 피해 중 하나로 결정). */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Expression|Debug")
	int32 HitDecisionCount = 0;

	/** 이 캐릭터의 공격 시작 메시지 수. */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Expression|Debug")
	int32 AttackMessageCount = 0;

	/** 재생 중인 표정의 우선순위(없으면 0). */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Expression|Debug")
	int32 CurrentPriority = 0;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Expression|Debug")
	TObjectPtr<UAnimMontage> CurrentMontage = nullptr;

	/** 신호 바인딩 여부. */
	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Expression|Debug")
	bool bSignalsBound = false;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Face|Expression|Debug")
	bool bDeadFace = false;

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUninitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void BeginDestroy() override;

private:
	enum class EBlinkPhase : uint8 { Waiting, Closing, Holding, Opening, Shaped };

	void StartBlink();
	void FinishBlink();
	void CancelBlink();
	float EvaluateAlpha() const;
	void UpdateBlink(float DeltaSeconds);
	bool HasBlinkShape() const { return BlinkShape.Num() >= 3 && BlinkShapeRate > 0.f; }
	float SampleShape(const TArray<float>& Shape, float Time) const;
	float ShapeDuration() const;
	float ShapePeakTime() const;
	void StartShapedBlink(bool bRollDouble);
	void UpdateShapedBlink(float DeltaSeconds);
	bool IsBlinkSuppressed() const { return bBlinkSuppressed || bExpressionSuppress || bDeadFace; }

	void TryBindSignals();
	void UnbindSignals();
	void ResetExpressionState();
	void UpdateExpressions();
	bool IsExpressionActive() const;
	bool RequestExpression(const FTerEllieFaceExpression& Expression, FName Source);
	bool NotifyHitReactionInternal(ETerCombatReaction Reaction, FGameplayTag ReactionStage, FName Source);
	const FTerEllieFaceExpression* ExpressionForReaction(ETerCombatReaction Reaction, const FGameplayTag& Stage) const;

	void HandleAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message);
	UFUNCTION()
	void HandleReactionRequested(FTerCombatReactionResult Result, FVector AttackDirection);
	void HandleCombatResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution);

	EBlinkPhase Phase = EBlinkPhase::Waiting;
	float PhaseTime = 0.f;
	float WaitRemaining = 1.f;
	bool bBlinkSuppressed = false;
	bool bInDoubleBlink = false;
	bool bForceDoubleBlink = false;

	bool bExpressionSuppress = false;
	bool bDeathHoldPaused = false;
	bool bPendingDamageHit = false;
	int32 PendingDamageSerial = 0;
	int32 ReactionSerial = 0;

	FGameplayMessageListenerHandle AttackListener;
	FDelegateHandle CombatResolvedHandle;
	TWeakObjectPtr<UTerCombatComponent> BoundCombat;
	TWeakObjectPtr<UTerDamageReceiverComponent> BoundDamageReceiver;
};
