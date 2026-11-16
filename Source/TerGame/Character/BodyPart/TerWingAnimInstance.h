#pragma once

#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "TerWingAnimInstance.generated.h"

class UAnimSequence;

/** 날개 클립(블렌더 Wing_Block_<이름> 액션). */
UENUM(BlueprintType)
enum class ETerWingClip : uint8
{
	Open,
	Close,
	Transform,
	Return,
	Dash,
	Count UMETA(Hidden)
};

/** 몸 전체 클립 상태(양쪽 날개). */
UENUM(BlueprintType)
enum class ETerWingBodyState : uint8
{
	Idle,
	Transform,
	Return,
	Dash
};

/** 애님 시퀀스 하나를 일정 간격으로 뽑은 날개 뼈 로컬 변환(IK가 구워진 값). */
struct FTerWingClipTable
{
	float Length = 0.f;
	float Step = 1.f / 60.f;
	int32 Samples = 0;
	TArray<FTransform> Locals;  // Samples * BoneCount, 날개 메시 뼈 순서
	TArray<bool> Affects;       // 뼈마다: 레퍼런스와 다르게 움직이는가(키가 있거나 IK로 끌려감)
	TArray<float> BladeOpenness[2];  // 샘플마다 그 쪽 블레이드의 열림 정도(Open/Close만)
	bool IsValid() const { return Samples >= 2; }
};

struct FTerWingAnimInstanceProxy : public FAnimInstanceProxy
{
	FTerWingAnimInstanceProxy() = default;
	explicit FTerWingAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	struct FSideBones
	{
		int32 Upper = INDEX_NONE, Mid = INDEX_NONE, Lower = INDEX_NONE, Blade = INDEX_NONE;  // mesh bone indices
		bool IsValid() const { return Upper != INDEX_NONE && Mid != INDEX_NONE && Lower != INDEX_NONE && Blade != INDEX_NONE; }
	};
	FSideBones Bones[2];
	TArray<FTransform> Locals;  // 게임 스레드가 계산한 날개 뼈 로컬 변환(메시 뼈 순서)
	FVector Offset[2] = {FVector::ZeroVector, FVector::ZeroVector};
	bool bEnableIK = true;
	int32 FabrikIterations = 10;
};

/**
 * 날개 파츠(사용자 2026-11-13). 그래프 노드 없이 게임 스레드가 뼈 로컬 변환을 만들고 C++ 프록시가 쓴다.
 * - 클립은 블렌더 액션 그대로(IK가 구워진 절대 자세): Open, Close, Transform, Return(ReturnTransform), Dash.
 * - 날개별 층: 그 날개에 꽂히는 무기(왼쪽 Stowed_Weapon1 카타나, 오른쪽 Stowed_Weapon2 대검)를 뽑으면 Open, 넣으면 Close를
 *   그 날개만 재생한다. 열림 정도 하나로 두 클립을 오가므로 도중에 바뀌어도 튀지 않는다.
 * - 몸 층(양쪽): 차지 충전 중(Ter.Player.State.Action.Charge) Transform을 재생하고 끝 프레임을 유지, 충전이 끝나면(시전·취소)
 *   Return, 대쉬(Ter.Player.State.Action.Dash)는 대기 중일 때만 Dash. 그 클립이 움직이는 뼈만 덮어쓴다(Dash는 IK 체인만).
 * - IK 흔들림: wing_upper·mid·lower를 FABRIK으로 풀어 체인 끝을 (클립이 만든 끝 위치 + 흔들림)으로 보낸다.
 *   흔들림은 목표점의 실제 가속도(이동·회전·위아래)를 받는 스프링.
 */
UCLASS(Transient, Blueprintable)
class TERGAME_API UTerWingAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// 리그 루프가 임포트하는 경로가 기본값(ABP 클래스 기본값에서 바꿀 수 있다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing")
	TSoftObjectPtr<UAnimSequence> OpenAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_Wing_Open.A_Ellie_Wing_Open")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing")
	TSoftObjectPtr<UAnimSequence> CloseAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_Wing_Close.A_Ellie_Wing_Close")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing")
	TSoftObjectPtr<UAnimSequence> TransformAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_Wing_Transform.A_Ellie_Wing_Transform")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing")
	TSoftObjectPtr<UAnimSequence> ReturnAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_Wing_ReturnTransform.A_Ellie_Wing_ReturnTransform")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing")
	TSoftObjectPtr<UAnimSequence> DashAnim = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_Wing_Dash.A_Ellie_Wing_Dash")));

	// 무기 표현 컴포넌트의 Stowed 소켓 이름: 이 무기를 뽑으면 그쪽 날개가 열린다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing")
	FName StowedSocket_L = TEXT("Stowed_Weapon1");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing")
	FName StowedSocket_R = TEXT("Stowed_Weapon2");

	// 열고 닫는 속도 배율(1 = 시퀀스 길이 그대로).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing", meta=(ClampMin="0.05"))
	float PlayRate = 1.f;

	// 몸 클립 속도 배율과 전환(크로스페이드) 시간(초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Body", meta=(ClampMin="0.05"))
	float BodyPlayRate = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Body", meta=(ClampMin="0.0"))
	float BodyFadeTime = 0.15f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Body", meta=(ClampMin="0.0"))
	float DashFadeTime = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Sway")
	bool bEnableSway = true;

	// 흔들림 스프링 고유 진동수(Hz)와 감쇠비(1 미만 = 출렁임).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Sway", meta=(ClampMin="0.1"))
	float SwayFrequency = 1.6f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Sway", meta=(ClampMin="0.05", ClampMax="2.0"))
	float SwayDampingRatio = 0.5f;

	// 관성 배율: 1이면 목표점 가속도 a에 대해 정상 상태 처짐 a / (2πf)^2.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Sway", meta=(ClampMin="0.0"))
	float InertiaScale = 1.f;

	// 가속도 상한(cm/s^2): 순간이동·한 프레임 자세 급변이 날개를 튀기지 않게.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Sway", meta=(ClampMin="0.0"))
	float MaxAcceleration = 2500.f;

	// 흔들림 최대 거리(cm, IK 목표 기준). 부드럽게 포화한다(tanh): 한계에 딱 부딪히지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Sway", meta=(ClampMin="0.0"))
	float MaxOffset = 15.f;

	// 위아래 가속도 반영 비율(달리기 발걸음의 튐을 줄이려면 낮춘다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Sway", meta=(ClampMin="0.0"))
	float VerticalScale = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|IK")
	bool bEnableIK = true;

	// 확인값.
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float OpennessL = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float OpennessR = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	FVector SwayOffsetL = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	FVector SwayOffsetR = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	bool bDrawnL = false;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	bool bDrawnR = false;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	ETerWingBodyState BodyState = ETerWingBodyState::Idle;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float BodyTime = 0.f;

	// 몸 층 가중치(0 = 날개별 층만, 1 = 몸 클립)와 이전 몸 클립에서 넘어오는 크로스페이드(0 = 이전, 1 = 지금).
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float BodyWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float BodyFade = 1.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	bool bCharging = false;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	bool bDashing = false;

	// 표를 만들 때 블레이드가 접힘-열림 호에서 벗어난 최대 각도(도).
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float BladeArcErrorDeg = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	int32 ResetCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float AccelL = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float AccelR = 0.f;

	// 클립마다 움직이는 뼈 수(Open, Close, Transform, Return, Dash).
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	TArray<int32> ClipAffectedBones;

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	friend struct FTerWingAnimInstanceProxy;

	struct FSideState
	{
		float Openness = 0.f;
		bool bOpening = false;
		float TableTime = 0.f;
		bool bDrawn = false;
		FVector Spring = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		FVector Offset = FVector::ZeroVector;
		FVector PrevPoint = FVector::ZeroVector;
		FVector PrevVelocity = FVector::ZeroVector;
		int32 History = 0;
	};

	struct FClipRef
	{
		ETerWingClip Clip = ETerWingClip::Count;  // Count = none
		float Time = 0.f;
	};

	void Setup();
	void BuildTable(const UAnimSequence* Anim, FTerWingClipTable& Out) const;
	const FTerWingClipTable* Table(ETerWingClip Clip) const;
	void SampleLocal(const FTerWingClipTable& Table, float Time, int32 Bone, FTransform& Out) const;
	float SampleOpenness(const FTerWingClipTable& Table, int32 Side, float Time) const;
	float TimeForOpenness(const FTerWingClipTable& Table, int32 Side, float Openness) const;
	void UpdateOpenClose(int32 Side, float DeltaSeconds);
	void UpdateBody(float DeltaSeconds, bool bChargeTag, bool bDashTag);
	void EnterBody(ETerWingBodyState State, float StartTime, bool bFadeFromCurrent);
	void UpdateSway(int32 Side, float DeltaSeconds, const FTransform& ComponentToWorld);
	void ComposeLocals();
	static float Len(const FTerWingClipTable* T) { return T ? T->Length : 0.f; }
	static ETerWingClip ClipFor(ETerWingBodyState State);

	bool bSetup = false;
	int32 BoneCount = 0;
	TArray<FTransform> RefLocals;
	TArray<int32> BoneSide;  // 0 = _l, 1 = _r, -1 = center
	TArray<FTransform> ComposedLocals;
	FTerWingAnimInstanceProxy::FSideBones SideBones[2];
	int32 BladeBone[2] = {INDEX_NONE, INDEX_NONE};
	FTerWingClipTable Tables[static_cast<int32>(ETerWingClip::Count)];
	FSideState Side[2];
	FClipRef Current;   // 지금 몸 클립
	FClipRef Previous;  // 크로스페이드로 넘어오는 이전 몸 클립(시간 고정)
	bool bPrevCharge = false;
	bool bPrevDash = false;
	double LastUpdateTime = -1.0;
};
