#pragma once

#include "Engine/DataAsset.h"
#include "Curves/CurveFloat.h"
#include "Player/Data/TerAnimSpeedMatch.h"
#include "Camera/Effect/TerDodgeRadarSettings.h"
#include "VFX/TerAfterimageTypes.h"
#include "TerCharacterMovementProfile.generated.h"

class UCurveFloat;
class UNiagaraSystem;
class UTerAfterimagePreset;

USTRUCT(BlueprintType)
struct TERGAME_API FTerDirectionalSpeeds
{
	GENERATED_BODY()

	FTerDirectionalSpeeds() = default;
	FTerDirectionalSpeeds(float InForwardSpeed, float InSideSpeed, float InBackwardSpeed)
		: ForwardSpeed(InForwardSpeed), SideSpeed(InSideSpeed), BackwardSpeed(InBackwardSpeed) {}

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speed", meta=(ClampMin="0.0", Units="cm/s"))
	float ForwardSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speed", meta=(ClampMin="0.0", Units="cm/s"))
	float SideSpeed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speed", meta=(ClampMin="0.0", Units="cm/s"))
	float BackwardSpeed = 0.0f;
};

UCLASS(BlueprintType, Const)
class TERGAME_API UTerCharacterMovementProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	UTerCharacterMovementProfile();

	virtual void PostLoad() override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds")
	FTerDirectionalSpeeds WalkSpeeds = FTerDirectionalSpeeds(200.0f, 180.0f, 150.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds")
	FTerDirectionalSpeeds RunSpeeds = FTerDirectionalSpeeds(500.0f, 350.0f, 300.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds")
	FTerDirectionalSpeeds SprintSpeeds = FTerDirectionalSpeeds(700.0f, 700.0f, 700.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds")
	FTerDirectionalSpeeds CrouchSpeeds = FTerDirectionalSpeeds(225.0f, 200.0f, 180.0f);

	/** Multiplies RunSpeeds while the owner lacks State_InCombat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds|OutOfCombat", meta=(ClampMin="1.0", UIMax="2.0"))
	float OutOfCombatRunSpeedMultiplier = 1.0f;

	/** Multiplies SprintSpeeds while the owner lacks State_InCombat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds|OutOfCombat", meta=(ClampMin="1.0", UIMax="2.0"))
	float OutOfCombatSprintSpeedMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jumping", meta=(ClampMin="0.0", Units="cm/s"))
	float JumpZVelocity = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jumping", meta=(ClampMin="0.0"))
	float GravityScale = 2.5f;

	/** 대쉬 정상 종료 후 대쉬 공격을 허용하는 시간입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sprint Attack", meta=(ClampMin="0.0", Units="s"))
	float DashAttackGraceTime = 0.2f;

	/** Minimum clearance from the capsule bottom to the ground to start a jump attack. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jump Attack", meta=(ClampMin="0.0", Units="cm", ToolTip="점프 공격을 시작할 수 있는 최소 높이입니다. 캡슐 발밑에서 지면까지의 거리로 판정합니다."))
	float JumpAttackMinHeight = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jump Attack|Strong", meta=(ClampMin="0.0", Units="cm", ToolTip="하강 중 캡슐 발밑과 지면 사이의 거리가 이 값 이하이면 End 모션을 미리 재생합니다. 실제 착지까지 하강은 계속되며 End의 타격 노티파이는 공중에서도 실행됩니다. 0이면 착지 시 전환합니다."))
	float JumpAttackEndStartHeight = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jump Attack|Strong", meta=(ClampMin="0.0", Units="cm", ToolTip="Start 모션 동안 추가로 상승할 높이입니다. 0이면 상승하지 않습니다."))
	float JumpAttackRiseHeight = 20.0f;

	/** X: Start section progress (0-1). Y: fraction of Rise Height (0-1). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jump Attack|Strong", meta=(ToolTip="Start 구간의 상승 진행을 조절하는 커브입니다. X는 실제 모션 진행률, Y는 상승 높이의 비율이며 모두 0~1 범위로 적용됩니다. 기본값은 끝으로 갈수록 느려지는 Ease-out입니다."))
	FRuntimeFloatCurve JumpAttackRiseCurve;

	/** Downward acceleration after the Start montage section finishes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jump Attack|Strong", meta=(ClampMin="1.0", Units="cm/s^2", ToolTip="Start 이후 아래로 가속하는 강도입니다. 높을수록 강하 속도가 빠르게 증가합니다."))
	float JumpAttackDownwardAcceleration = 6000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jump Attack|Strong", meta=(ClampMin="1.0", Units="cm/s", ToolTip="점프 공격의 최대 강하 속도입니다. 강하 가속도로 빨라지더라도 이 속도를 넘지 않으며 물리 볼륨의 종단 속도 제한도 적용됩니다."))
	float JumpAttackMaxDownwardSpeed = 1800.0f;

	/** X: distance at the lower height. Y: distance at the upper height. Equal values give a fixed distance. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jump Attack|Strong", meta=(ClampMin="0.0", Units="cm", ToolTip="발동 높이에 따른 전체 목표 전진 거리이며 착지 슬라이드 거리도 포함합니다. X는 낮은 높이의 거리, Y는 높은 높이의 거리입니다. 둘 다 300으로 설정하면 고정 300cm를 목표로 하며 장애물이나 중간 착지 시 짧아질 수 있습니다."))
	FVector2D JumpAttackForwardDistanceRange = FVector2D(300.0, 600.0);

	/** Capsule-bottom clearance used to interpolate the forward distance. X: lower height, Y: upper height. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jump Attack|Strong", meta=(ClampMin="0.0", Units="cm", ToolTip="전진 거리를 결정하는 발동 높이 범위입니다. X 이하에서는 거리 범위의 X, Y 이상에서는 거리 범위의 Y를 사용하고 그 사이는 보간합니다. 높이는 캡슐 발밑에서 측정합니다."))
	FVector2D JumpAttackForwardHeightRange = FVector2D(100.0, 1000.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jump Attack|Strong", meta=(ClampMin="0.0", Units="cm", ToolTip="착지 후 감속하며 미끄러질 거리입니다. 전체 목표 전진 거리 안에서 이 거리를 미리 확보하며, 0이면 슬라이드하지 않습니다. 벽이나 턱에 막히면 중단합니다."))
	float JumpAttackLandingSlideDistance = 50.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jump Attack|Strong", meta=(ClampMin="0.0", Units="s", ToolTip="착지 슬라이드의 감속 시간입니다. 0이면 공중 전진 속도와 슬라이드 거리로 자동 계산하여 속도를 연결합니다. 양수이면 지정한 시간에 맞춰 감속합니다."))
	float JumpAttackLandingSlideDuration = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jump Attack", meta=(ClampMin="1.0", Units="cm", ToolTip="점프 공격 높이를 측정하는 아래 방향 지면 검사의 최대 거리입니다. 범위 안에 지면이 없으면 발동하지 않으며 디버그에도 지면을 찾지 못했다고 표시합니다."))
	float JumpAttackGroundTraceDistance = 100000.0f;

	UPROPERTY()
	FTerDodgeRadarSettings DodgeRadar;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Speeds")
	TObjectPtr<UCurveFloat> StrafeSpeedMapCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anim Speed Match",
		meta=(ClampMin="1.0", ClampMax="1.3", ToolTip="속도 차이 중 보폭으로 처리할 최대 배율입니다. 모든 Gait와 방향에 적용하며 나머지는 재생 속도로 보정합니다. 다리 길이 한계 때문에 1.0~1.2를 권장합니다."))
	float MaxStrideScale = 1.15f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anim Speed Match",
		meta=(ClampMin="0.0", ToolTip="재생 속도 보정의 상한입니다. 넘는 만큼은 보정하지 않아 발이 미끄러질 수 있습니다. 0이면 제한하지 않습니다."))
	float MaxPlayRateMultiplier = 1.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Anim Speed Match", meta=(ClampMin="0.0",
		ToolTip="보정값이 목표값으로 따라가는 보간 속도입니다. 0이면 즉시 적용합니다."))
	float AnimSpeedMatchInterpSpeed = 8.0f;

	/** 현재 설정으로 계산한 보정 수치입니다. 수정할 수 없으며 위 값을 바꾸면 갱신됩니다. */
	UPROPERTY(VisibleAnywhere, Transient, Category="Anim Speed Match|Preview")
	TArray<FTerAnimSpeedMatchPreview> AnimSpeedMatchPreview;

	FTerAnimSpeedMatch CalculateAnimSpeedMatch(float MoveSpeed, float AnimSpeed) const;

	/** GASP 애니메이션 원본 이동속도입니다. 보정 비율의 기준이며 에디터에서 조절하지 않습니다. */
	static const FTerDirectionalSpeeds WalkAnimSpeeds;
	static const FTerDirectionalSpeeds RunAnimSpeeds;
	static const FTerDirectionalSpeeds SprintAnimSpeeds;
	static const FTerDirectionalSpeeds CrouchAnimSpeeds;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Camera", meta=(ClampMin="0.0", ClampMax="1.0",
		ToolTip="이동 중 카메라 좌우 감도 배율입니다. 정지 시 1에서 Run 전진 속도에 도달하면 이 값이 됩니다. 조준·포커스·대시 중에는 적용하지 않습니다. 1이면 끕니다."))
	float MovingLookYawScale = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rotation", meta=(ClampMin="0.0", Units="deg/s"))
	float NormalRotationSpeed = 540.0f;

	/** 비락온 정지 가드에서 카메라와의 방향 차이가 이 각도에 도달하면 회전합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Turn In Place", meta=(ClampMin="0.1", ClampMax="180.0", Units="deg"))
	float GuardTurnStartAngle = 45.0f;

	/** 회전 시작 이후 방향 차이가 이 각도 이하이면 멈춥니다. 시작 각도보다 작게 설정합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Turn In Place", meta=(ClampMin="0.0", ClampMax="179.9", Units="deg"))
	float GuardTurnStopAngle = 10.0f;

	/** 커브가 없을 때의 회전 속도이며, 발 동작 재생 속도 1배의 기준입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Turn In Place", meta=(ClampMin="0.0", Units="deg/s"))
	float GuardTurnRotationSpeed = 180.0f;

	/** X: 남은 회전 각도(0~180도), Y: 회전 속도(도/초). 비어 있으면 고정 속도를 사용합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Guard|Turn In Place")
	TObjectPtr<UCurveFloat> GuardTurnRotationSpeedCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rotation", meta=(ClampMin="0.0", Units="deg/s"))
	float AttackRotationSpeed = 1080.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Aim Assist")
	bool bEnableAttackAimAssist = true;

	/** Maximum horizontal gap between the player and target collision cylinders. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Aim Assist", meta=(ClampMin="0.0", Units="cm", EditCondition="bEnableAttackAimAssist"))
	float AttackAimAssistSearchDistance = 300.0f;

	/** Half-angle around movement input, or current facing while input is neutral. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Aim Assist", meta=(ClampMin="0.0", ClampMax="90.0", Units="deg", EditCondition="bEnableAttackAimAssist"))
	float AttackAimAssistSearchHalfAngle = 45.0f;

	/** Maximum difference between the bottoms of the collision cylinders. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Aim Assist", meta=(ClampMin="0.0", Units="cm", EditCondition="bEnableAttackAimAssist"))
	float AttackAimAssistMaxHeightDifference = 150.0f;

	/** Aim assist also ends when the attack's hit window begins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Aim Assist", meta=(ClampMin="0.0", Units="s", EditCondition="bEnableAttackAimAssist"))
	float AttackAimAssistDuration = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Aim Assist", meta=(ClampMin="0.0", Units="deg/s", EditCondition="bEnableAttackAimAssist"))
	float AttackAimAssistRotationSpeed = 360.0f;

	/** Subtracted from the previous target's direction/distance cost after eligibility checks. 0 disables the preference. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack Aim Assist", meta=(ClampMin="0.0", ClampMax="1.0", EditCondition="bEnableAttackAimAssist"))
	float AttackAimAssistPreviousTargetBonus = 0.2f;

	/** Input direction change that releases a held camera-relative movement basis. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rotation", meta=(ClampMin="0.0", ClampMax="180.0", Units="deg"))
	float MovementReferenceYawReleaseAngle = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rotation", meta=(ClampMin="0.0", Units="deg/s",
		ToolTip="이동 중 카메라 기준 이동 방향이 카메라 회전을 따라가는 최대 속도입니다. 빠른 카메라 회전에도 이동 궤적이 급변하지 않아 회전 시작 모션이 반복 선택되는 것을 줄입니다. 0이면 카메라를 즉시 따라갑니다."))
	float MovementReferenceYawRate = 360.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Acceleration", meta=(ClampMin="0.0", Units="cm/s^2"))
	float MaxAcceleration = 800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Acceleration", meta=(Units="cm/s"))
	FVector2D SprintAccelerationSpeedRange = FVector2D(300.0, 700.0);

	/** Acceleration at the lower (X) and upper (Y) speeds of SprintAccelerationSpeedRange. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Acceleration", meta=(Units="cm/s^2"))
	FVector2D SprintAccelerationRange = FVector2D(800.0, 300.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Braking", meta=(ClampMin="0.0", Units="cm/s^2"))
	float BrakingDecelerationWithoutInput = 2000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Braking", meta=(ClampMin="0.0", Units="cm/s^2"))
	float BrakingDecelerationWithInput = 500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Friction", meta=(ClampMin="0.0"))
	float GroundFriction = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Friction", meta=(Units="cm/s"))
	FVector2D SprintFrictionSpeedRange = FVector2D(0.0, 500.0);

	/** Friction at the lower (X) and upper (Y) speeds of SprintFrictionSpeedRange. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Friction")
	FVector2D SprintFrictionRange = FVector2D(5.0, 3.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="1.0", Units="cm/s"))
	float DashSpeed = 1000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="0.01", Units="s"))
	float DashDuration = 0.3f;

	/** 대쉬 시작 시 메시의 root 위치에 한 번 생성합니다. 캐릭터를 따라가지 않으며, 비우면 생성하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(DisplayName="Smoke Effect"))
	TObjectPtr<UNiagaraSystem> DashSmokeEffect;

	/** Initial real-time duration of a just dodge: the world and the player are both slowed by the curve. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Just Dodge", meta=(ClampMin="0.0", Units="s"))
	float JustDodgeSlowMotionDuration = 0.5f;

	/** The curve's initial Y is the world multiplier, held through the initial slow motion and bullet time. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Just Dodge")
	FRuntimeFloatCurve JustDodgeSlowMotionCurve;

	/** Real seconds to emit afterimages after a successful just dodge. Zero disables emission. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Afterimage", meta=(ClampMin="0.0", Units="s"))
	float JustDodgeAfterimageDuration = 1.0f;

	/** 지정하면 프리셋 값을 씁니다(시간은 실제 시간). 비우면 아래에 직접 넣은 값을 씁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Afterimage", meta=(DisplayName="Preset"))
	TObjectPtr<UTerAfterimagePreset> DashAfterimagePreset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Afterimage",
		meta=(DisplayName="Type", EditCondition="DashAfterimagePreset == nullptr"))
	ETerAfterimageType DashAfterimageType = ETerAfterimageType::Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Afterimage",
		meta=(DisplayName="Spawn Timing", EditCondition="DashAfterimagePreset == nullptr"))
	FTerTimeValue DashAfterimageSpawnTiming = {0.05f, ETerTimeBasis::Real};

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Afterimage",
		meta=(DisplayName="Lifetime Timing", EditCondition="DashAfterimagePreset == nullptr"))
	FTerTimeValue DashAfterimageLifetimeTiming = {0.3f, ETerTimeBasis::Real};

	/** 이전 값 확인용입니다. 런타임에서 사용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Afterimage",
		meta=(ClampMin="0.0", Units="s", DisplayName="Spawn Interval (Legacy)", EditCondition="DashAfterimagePreset == nullptr"))
	float DashAfterimageSpawnInterval = 0.05f;

	/** 이전 값 확인용입니다. 런타임에서 사용하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Afterimage",
		meta=(ClampMin="0.01", Units="s", DisplayName="Snapshot Lifetime (Legacy)", EditCondition="DashAfterimagePreset == nullptr"))
	float DashAfterimageLifetime = 0.3f;

	/** Mesh 잔상 전용. 각 잔상의 본체가 이 Niagara로 흩어지며 사라집니다. 비우면 Niagara 없이 머티리얼로만 사라집니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Afterimage",
		meta=(DisplayName="Dissolve Niagara",
			EditCondition="DashAfterimagePreset == nullptr && DashAfterimageType == ETerAfterimageType::Mesh"))
	TObjectPtr<UNiagaraSystem> DashAfterimageDissolveNiagara;

	/** 잔상 생성 후 Dissolve Niagara가 시작되는 시간(실제 시간). Snapshot Lifetime보다 크면 Lifetime에 맞춰 시작합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash|Afterimage",
		meta=(ClampMin="0.0", Units="s", DisplayName="Dissolve Start Time",
			EditCondition="DashAfterimagePreset == nullptr && DashAfterimageType == ETerAfterimageType::Mesh && DashAfterimageDissolveNiagara != nullptr"))
	float DashAfterimageDissolveStartTime = 0.3f;

	/** The preset's settings, or the dash values above when no preset is assigned. */
	FTerAfterimageSettings GetDashAfterimageSettings() const;

	/** Normalized dash progress at which invulnerability begins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="0.0", ClampMax="1.0"))
	float DashInvulnerabilityStartRatio = 0.2f;

	/** Normalized dash progress at which invulnerability ends. End <= Start disables the window. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="0.0", ClampMax="1.0"))
	float DashInvulnerabilityEndRatio = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="1"))
	int32 DashAnimationCount = 2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="1"))
	int32 DashMaxCharges = 2;

	/** Shared Player seconds to restore one charge. Zero disables the recharge wait. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="0.0", Units="s"))
	float DashRechargeTime = 3.0f;

	/** Speed multiplier over normalized time. A constant value of 1 preserves DashSpeed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash")
	TObjectPtr<UCurveFloat> DashSpeedCurve;

private:
	void RefreshAnimSpeedMatchPreview();
};
