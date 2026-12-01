#pragma once

#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "TerWingAnimInstance.generated.h"

class UAnimSequence;

/** 날개 클립(블렌더 Wing_Block_<이름> / Wing_Mech_<이름> 액션). */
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

/** 메카닉 날개 이동 상태(우선순위 Dash > Air > Sprint > Run > Folded). */
UENUM(BlueprintType)
enum class ETerWingMechState : uint8
{
	Folded,
	Run,
	Air,
	Dash,
	Sprint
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
 *   메카닉 날개(2026-11-20)는 체인 wing_humerus·forearm·hand·tip을 쓴다(뼈 이름으로 찾음). 열림 정도는 블록 날개는
 *   blade, 메카닉 날개는 forearm의 로컬 회전으로 잰다(메카닉 tip은 로컬로 움직이지 않음).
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

	// 하위 클래스 훅(메카닉 날개, 2026-11-20): Setup 끝에 추가 표를 만들고, 매 프레임 ComposedLocals를 채운다.
	// 기본 UpdateWingPose = 몸 층(UpdateBody) + 날개별 무기 열림(UpdateOpenClose) + ComposeLocals.
	virtual void OnSetupExtra() {}
	virtual void UpdateWingPose(float DeltaSeconds);
	// 뮤리엘 날개(2026-11-30 v004): 차지 클립 시작 시각(기본 0 = 처음부터), 몸 클립(Return/Dash)이 끝까지 재생됐을 때.
	virtual float GetTransformStartTime() const { return 0.f; }
	virtual void OnBodyClipFinished(ETerWingBodyState State) {}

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
	int32 BladeBone[2] = {INDEX_NONE, INDEX_NONE};     // 체인 끝(흔들림 기준점): wing_blade 또는 wing_tip
	int32 OpennessBone[2] = {INDEX_NONE, INDEX_NONE};  // 열림 정도를 재는 뼈: 블록 wing_blade, 메카닉 wing_forearm
	FTerWingClipTable Tables[static_cast<int32>(ETerWingClip::Count)];
	FSideState Side[2];
	FClipRef Current;   // 지금 몸 클립
	FClipRef Previous;  // 크로스페이드로 넘어오는 이전 몸 클립(시간 고정)
	bool bPrevCharge = false;
	bool bPrevDash = false;
	double LastUpdateTime = -1.0;
	// false (블록 날개): Transform/Return이 서로 거꾸로 된 클립이라 도중 전환은 같은 자세의 시간에서 시작한다.
	// true (뮤리엘 날개 2026-11-30): 차지/발사 클립이 서로 거꾸로가 아니어서 늘 처음부터 재생한다.
	bool bBodyClipsFromStart = false;
};

/**
 * 메카닉 날개(블렌더 Wing_Mech, 사용자 2026-11-20). 무기 열림(경첩)과 몸 클립은 쓰지 않는다.
 * 이동 상태로 편다(사용자 2026-11-20 "대시 중, 달리기 중, 공중 체공 중에 날개가 펴집니다"):
 * - 상태: Dash(IsDashing 또는 Dash 태그) > Air(IsFalling) > Sprint(질주 걸음/질주 상태) > Run(Run 걸음) > Folded.
 *   Run/Sprint는 지면 속도가 MinRunSpeed를 넘을 때만.
 * - 자세는 블렌더 정지 클립(A_Ellie_WingMech_Glide/Run/Dash/TurnIn/TurnOut). 접힘 = Close 끝 프레임.
 *   상태 자세 P = Run, Glide, Dash 순서로 정규화 가중치 순차 블렌드(가중치는 StateBlendTime으로 따라감).
 *   대시와 질주는 Dash 자세(활짝 펼침, 사용자 2026-11-21 "대시하거나, 질주했을 때 날개가 활짝 펴지게").
 * - 날개 조정(사용자 2026-11-21 "정면으로만 달리면 항상 활짝, 옆으로 움직이거나 할 때만 조정"):
 *   t = clamp(요 각속도 / TurnRateFull + 옆 이동 비율, -1, 1). 옆 이동 비율 = (속도의 오른쪽 성분 / 속력) / sin(LateralFullAngle),
 *   몸이 이동 방향을 따라 돌지 않을 때(옆걸음·조준·락온 등 bOrientRotationToMovement 꺼짐)만 쓴다: 이동 방향을 따라 도는
 *   달리기에서는 몸이 속도보다 먼저 돌아 옆 이동 성분이 회전과 반대 부호가 되므로(PIE 2026-11-21) 요 각속도만 본다.
 *   둘 다 저역 통과. 정면 직진이면 0. t > 0 = 오른쪽으로 돌거나 오른쪽으로 감 = 오른쪽 날개가 안쪽.
 *   k = clamp(|t| * TurnScale, 0, 1) * 펼침. 안쪽 날개는 Glide→TurnIn, 바깥 날개는 Glide→TurnOut의 로컬 회전 차이를 k만큼 더한다.
 * - 최종 = Blend(접힘, P, smoothstep(열림)). 흔들림(FABRIK 스프링)은 부모와 같다.
 */
UCLASS(Transient, Blueprintable)
class TERGAME_API UTerWingMechAnimInstance : public UTerWingAnimInstance
{
	GENERATED_BODY()

public:
	UTerWingMechAnimInstance();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech")
	TSoftObjectPtr<UAnimSequence> GlidePose = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMech_Glide.A_Ellie_WingMech_Glide")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech")
	TSoftObjectPtr<UAnimSequence> RunPose = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMech_Run.A_Ellie_WingMech_Run")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech")
	TSoftObjectPtr<UAnimSequence> DashPose = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMech_Dash.A_Ellie_WingMech_Dash")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech")
	TSoftObjectPtr<UAnimSequence> TurnInPose = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMech_TurnIn.A_Ellie_WingMech_TurnIn")));

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech")
	TSoftObjectPtr<UAnimSequence> TurnOutPose = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Ter/Ellie/Wing/A_Ellie_WingMech_TurnOut.A_Ellie_WingMech_TurnOut")));

	// 달리기로 보는 지면 속도(cm/s). 걸음이 Walk이면 펴지 않는다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech", meta=(ClampMin="0.0"))
	float MinRunSpeed = 150.f;

	// 접힘 -> 펼침 시간(초), 대쉬는 더 빠르게. 펼침 -> 접힘 시간.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech", meta=(ClampMin="0.01"))
	float OpenTime = 0.3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech", meta=(ClampMin="0.01"))
	float DashOpenTime = 0.15f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech", meta=(ClampMin="0.01"))
	float CloseTime = 0.45f;

	// 상태가 끝난 뒤 접기 시작할 때까지 기다리는 시간(초): 착지·걸음 사이 깜빡임 방지.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech", meta=(ClampMin="0.0"))
	float CloseDelay = 0.25f;

	// 상태 자세 사이 전환 시간(초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech", meta=(ClampMin="0.01"))
	float StateBlendTime = 0.2f;

	// 질주(Sprint)일 때 Dash 자세 비율(1 = 대시와 같은 활짝 펼침, 나머지는 Run 자세).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech", meta=(ClampMin="0.0", ClampMax="1.0"))
	float SprintDashBlend = 1.f;

	// 이동 방향이 몸 정면에서 이 각도(도)만큼 옆으로 벗어나면 옆 이동 조정이 최대(90 = 완전히 옆, 대각선 45도는 0.71).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech", meta=(ClampMin="5.0", ClampMax="90.0"))
	float LateralFullAngle = 90.f;

	// 이 요 각속도(도/초)에서 회전 반응이 최대.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech", meta=(ClampMin="1.0"))
	float TurnRateFull = 240.f;

	// 요 각속도 저역 통과 시간 상수(초).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech", meta=(ClampMin="0.0"))
	float TurnSmoothTime = 0.12f;

	// 회전 반응 배율(결과 k는 0..1로 자름: 블렌더에서 확인한 TurnIn/TurnOut 자세를 넘지 않는다).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Wing|Mech", meta=(ClampMin="0.0"))
	float TurnScale = 1.f;

	// 확인용 강제 입력(PIE에서 켜고 끔).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug")
	bool bDebugForceState = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug")
	ETerWingMechState DebugState = ETerWingMechState::Folded;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug")
	bool bDebugOverrideTurn = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wing|Debug", meta=(ClampMin="-1.0", ClampMax="1.0"))
	float DebugTurn = 0.f;

	// 확인값.
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	ETerWingMechState MechState = ETerWingMechState::Folded;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float MechOpenness = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float MechSpread = 0.f;

	// X = Run, Y = Glide, Z = Dash.
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	FVector StateWeights = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float YawRateDeg = 0.f;

	// 옆 이동 비율(저역 통과, -1..1, + = 오른쪽).
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float LateralAmount = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	float TurnAmount = 0.f;

	// 날개별 회전 가중치(X = 왼쪽, Y = 오른쪽).
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	FVector2D TurnInWeight = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	FVector2D TurnOutWeight = FVector2D::ZeroVector;

	// 표마다 움직이는 뼈 수(Run, Glide, Dash, TurnIn, TurnOut 순서; -1 = 없음).
	UPROPERTY(BlueprintReadOnly, Category="Wing|Debug")
	TArray<int32> PoseAffectedBones;

protected:
	virtual void OnSetupExtra() override;
	virtual void UpdateWingPose(float DeltaSeconds) override;

private:
	enum EPose : int32 { PoseRun, PoseGlide, PoseDash, PoseTurnIn, PoseTurnOut, PoseCount };

	const FTerWingClipTable* PoseTable(int32 Pose) const { return PoseTables[Pose].IsValid() ? &PoseTables[Pose] : nullptr; }
	ETerWingMechState ReadState(bool& bOutSprint) const;
	void UpdateTurn(float DeltaSeconds);
	void ComposeMech();

	FTerWingClipTable PoseTables[PoseCount];
	float Weights[3] = {0.f, 0.f, 0.f};  // Run, Glide, Dash
	float Openness = 0.f;
	float CloseTimer = 0.f;
	float PrevYaw = 0.f;
	bool bHasYaw = false;
};
