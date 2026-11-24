#pragma once

#include "BoneControllers/AnimNode_SkeletalControlBase.h"
#include "Boss/Animation/TerGaitStateComponent.h"
#include "TerAnimNode_ProceduralGait.generated.h"

USTRUCT(BlueprintInternalUseOnly)
struct TERGAME_API FTerGaitLeg
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Leg")
	FBoneReference ThighBone;

	UPROPERTY(EditAnywhere, Category="Leg")
	FBoneReference CalfBone;

	UPROPERTY(EditAnywhere, Category="Leg")
	FBoneReference FootBone;

	// 몸(컴포넌트) 기준 발 기본 위치. 메시 공간 cm이며 Idle 자세의 foot 뼈 위치를 넣는다.
	UPROPERTY(EditAnywhere, Category="Leg")
	FVector HomeLocation = FVector::ZeroVector;

	// 같은 그룹 다리는 함께 걷고, 그룹끼리 번갈아 딛는다(6족은 세 다리씩 0/1).
	UPROPERTY(EditAnywhere, Category="Leg", meta=(ClampMin="0", ClampMax="1"))
	int32 Group = 0;

	// 1이면 이 다리는 입력 애니메이션(공격 몽타주 등)을 따른다. 커브가 없으면 0(절차적)이다.
	UPROPERTY(EditAnywhere, Category="Leg")
	FName AnimWeightCurveName;
};

// 절차적 걸음. 디딘 발은 월드에 고정하고, 발이 기본 위치에서 벗어나면 그룹 단위로 들어
// 몸의 이동/회전을 예측한 착지 위치로 옮긴다. 몸 자세는 입력 애니메이션을 그대로 쓴다.
USTRUCT(BlueprintInternalUseOnly)
struct TERGAME_API FTerAnimNode_ProceduralGait : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Settings")
	TArray<FTerGaitLeg> Legs;

	// 걸음마다 몸을 살짝 내리는 뼈(보통 pelvis). None이면 내리지 않는다.
	UPROPERTY(EditAnywhere, Category="Settings")
	FBoneReference PelvisBone;

	// 걷는 속도에서 한 걸음에 걸리는 시간.
	UPROPERTY(EditAnywhere, Category="Settings|Step", meta=(ClampMin="0.05", Units="s"))
	float StepDuration = 0.4f;

	// SprintSpeed 이상에서의 걸음 시간. 속도에 따라 StepDuration과 보간한다.
	UPROPERTY(EditAnywhere, Category="Settings|Step", meta=(ClampMin="0.05", Units="s"))
	float SprintStepDuration = 0.25f;

	UPROPERTY(EditAnywhere, Category="Settings|Step", meta=(ClampMin="1", Units="cm/s"))
	float SprintSpeed = 1100.0f;

	// 이동/회전 중 발이 기본 위치에서 이만큼(메시 공간 cm) 벗어나면 그 그룹이 걸음을 뗀다.
	UPROPERTY(EditAnywhere, Category="Settings|Step", meta=(ClampMin="1"))
	float StepTriggerDistance = 110.0f;

	// 멈춰 있을 때는 이보다 멀면 제자리로 한 걸음 정리한다.
	UPROPERTY(EditAnywhere, Category="Settings|Step", meta=(ClampMin="0"))
	float SettleDistance = 20.0f;

	// 기본 위치가 이 속도(메시 공간 cm/s)보다 빨리 움직이면 이동 중으로 본다.
	UPROPERTY(EditAnywhere, Category="Settings|Step", meta=(ClampMin="0"))
	float MovingSpeedThreshold = 15.0f;

	// 착지 위치를 착지 시점보다 얼마나 더 앞의 몸 위치로 잡을지(걸음 시간 대비). 0.5면 디딤 구간 중간에 발이 기본 위치를 지난다.
	UPROPERTY(EditAnywhere, Category="Settings|Step", meta=(ClampMin="0", ClampMax="2"))
	float LeadScale = 0.5f;

	// 몸 속도/회전 속도를 거르는 시간. 짧으면 반응이 빠르고 길면 걸음 목표가 덜 흔들린다.
	UPROPERTY(EditAnywhere, Category="Settings|Step", meta=(ClampMin="0.01", Units="s"))
	float VelocitySmoothingTime = 0.15f;

	UPROPERTY(EditAnywhere, Category="Settings|Step", meta=(ClampMin="0"))
	float StepHeight = 50.0f;

	// 그룹이 착지할 때 몸을 내리는 깊이(메시 공간 cm)와 시간.
	UPROPERTY(EditAnywhere, Category="Settings|Body", meta=(ClampMin="0"))
	float LandingDip = 4.0f;

	UPROPERTY(EditAnywhere, Category="Settings|Body", meta=(ClampMin="0.01", Units="s"))
	float LandingDipTime = 0.3f;

	// 다리 애니메이션 커브가 한 업데이트에 이만큼 넘게 떨어지면(몽타주 중단 등) 직전 자세에서 ReleaseBlendTime 동안 이어 붙인다.
	// 커브가 0에서 올라가기 시작할 때(애니메이션이 다리를 넘겨받을 때)도 같은 시간 동안 이어 붙인다.
	UPROPERTY(EditAnywhere, Category="Settings|Anim", meta=(ClampMin="0", ClampMax="1"))
	float ReleaseSnapThreshold = 0.2f;

	UPROPERTY(EditAnywhere, Category="Settings|Anim", meta=(ClampMin="0.01", Units="s"))
	float ReleaseBlendTime = 0.2f;

	// 다리 찍기: UTerGaitStateComponent에 지정된 공격 다리 하나를 아래 커브로 목표 지점까지 움직인다.
	// Weight 0~1(절차적 위치와의 블렌드), Reach 0 = 뗀 자리 ~ 1 = 목표(음수면 반대로 장전),
	// Lift = 바닥 기준 들기 높이(메시 공간 cm), Lean = 목표 쪽으로 몸 기울임 비율(음수면 반대로).
	UPROPERTY(EditAnywhere, Category="Settings|Attack")
	FName AttackWeightCurve = TEXT("LegAttack");

	UPROPERTY(EditAnywhere, Category="Settings|Attack")
	FName AttackReachCurve = TEXT("LegAttackReach");

	UPROPERTY(EditAnywhere, Category="Settings|Attack")
	FName AttackLiftCurve = TEXT("LegAttackLift");

	UPROPERTY(EditAnywhere, Category="Settings|Attack")
	FName AttackLeanCurve = TEXT("LegAttackLean");

	// 찍는 동안 발(foot)의 종아리 기준 각도를 입력 자세(Idle) 그대로 유지한다. 끄면 발이 컴포넌트 기준 입력 방향을 유지해
	// 종아리 각도가 바뀔 때 꺾여 보인다. LegAttack 가중치만큼 블렌드.
	UPROPERTY(EditAnywhere, Category="Settings|Attack")
	bool bKeepAttackFootAngle = true;

	// Lean 1일 때 몸(골반)이 목표 쪽으로 옮겨 가는 거리와 내려앉는 깊이(메시 공간 cm).
	UPROPERTY(EditAnywhere, Category="Settings|Attack", meta=(ClampMin="0"))
	float AttackLeanDistance = 30.0f;

	UPROPERTY(EditAnywhere, Category="Settings|Attack", meta=(ClampMin="0"))
	float AttackLeanDrop = 12.0f;

	// 찍는 다리의 무릎 방향 기준점: 엉덩이(thigh)에서 위로 AttackKneeHeight, 발 쪽(수평)으로 AttackKneeForward(메시 공간 cm).
	// 무릎이 위로 솟아 넓적다리가 서고 종아리가 아래로 향한다. 0이면 입력 자세의 무릎 위치를 쓴다(다리가 옆으로 벌어짐).
	UPROPERTY(EditAnywhere, Category="Settings|Attack", meta=(ClampMin="0"))
	float AttackKneeHeight = 300.0f;

	UPROPERTY(EditAnywhere, Category="Settings|Attack")
	float AttackKneeForward = 60.0f;

	// 상태 컴포넌트의 ReturnLegHome 요청: 발이 기본 위치에서 이보다 멀면(메시 공간 cm) 바닥에 댄 채 끌어서 보낸다.
	// 이 안이면 그대로 두고 평소 걸음(멈춘 뒤 자리 정리)에 맡긴다.
	UPROPERTY(EditAnywhere, Category="Settings|Attack", meta=(ClampMin="0"))
	float ReturnHomeMinDistance = 150.0f;

	// 끌어서 기본 위치까지 가는 시간.
	UPROPERTY(EditAnywhere, Category="Settings|Attack", meta=(ClampMin="0.01", Units="s"))
	float ReturnHomeTime = 0.15f;

	// 한 프레임에 컴포넌트가 이만큼(cm) 넘게 움직이면 순간이동으로 보고 발을 기본 위치로 되돌린다.
	// 입력 애니메이션 커브(0~0.8): 모든 다리의 기본 발 위치를 몸 중심 쪽으로 이 비율만큼 당긴다.
	// 다리를 모은 채로도 걸을 수 있다(주저앉기 추적형). 커브가 없으면 0.
	UPROPERTY(EditAnywhere, Category="Settings")
	FName GatherCurve = TEXT("LegGather");

	// 입력 애니메이션 커브(메시 공간 cm): 앞다리 한 쌍(좌우에서 기본 위치가 가장 앞인 다리)의 기본 발 위치를
	// 앞쪽(+)/몸 중심선 쪽(+)으로 옮긴다. 절차적 걸음이 그 자리로 발을 옮겨 딛고, 그 자리 기준으로 걷는다. 커브가 없으면 0.
	UPROPERTY(EditAnywhere, Category="Settings")
	FName FrontForwardCurve = TEXT("LegFrontForward");

	UPROPERTY(EditAnywhere, Category="Settings")
	FName FrontInwardCurve = TEXT("LegFrontInward");

	UPROPERTY(EditAnywhere, Category="Settings", meta=(ClampMin="0"))
	float TeleportDistance = 500.0f;

	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	// 게임 스레드에서 직전 평가의 다리 상태를 소유 액터의 UTerGaitStateComponent에 올린다.
	virtual bool HasPreUpdate() const override { return true; }
	virtual void PreUpdate(const UAnimInstance* InAnimInstance) override;

protected:
	virtual void UpdateInternal(const FAnimationUpdateContext& Context) override;
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;

private:
	struct FLegState
	{
		FVector PlantedWorld = FVector::ZeroVector;
		FVector SwingStartWorld = FVector::ZeroVector;
		FVector SwingTargetWorld = FVector::ZeroVector;   // 발을 뗄 때 정하고 이후 천천히만 보정한다
		float SwingAlpha = 1.0f;     // 1 = 디딤
		bool bAnimated = false;      // 입력 애니메이션이 이 다리를 (일부라도) 맡는 중
		bool bInitialized = false;
		float LastAnimWeight = 0.0f;
		// 애니메이션이 갑자기 다리를 놓으면(몽타주 중단 등) 마지막 출력 자세에서 이어 붙인다.
		FTransform LastOutput[3];
		FTransform ReleaseFrom[3];
		float ReleaseElapsed = 1.0e6f;
		bool bHasLastOutput = false;
		// 다리 찍기 중. 시작할 때 발 위치에서 출발해 Reach가 0으로 돌아오면 그 자리에 다시 딛는다.
		bool bAttacking = false;
		// 찍기 가중치가 내려가기 시작하면 그때 발 자리(바닥 높이)에 고정하고, 커브가 다리를 거두는 동안에도 그 자리에 둔다.
		bool bAttackHolding = false;
		bool bAttackLanded = false;
		// ReturnLegHome으로 바닥을 끌며 기본 위치로 가는 중. 이 동안은 걸음에서 빠진다.
		bool bReturning = false;
		float ReturnAlpha = 0.0f;
		FVector ReturnStartWorld = FVector::ZeroVector;   // Reach가 1에 닿았나(꽂혔나). 이후 거둘 때는 몸 기준 기본 위치로 돌아온다.
		float LastAttackWeight = 0.0f;
		FVector AttackHoldWorld = FVector::ZeroVector;
		FVector AttackStartWorld = FVector::ZeroVector;
		FVector LastFootWorld = FVector::ZeroVector;
	};

	TArray<FLegState> States;
	FTransform LastComponentTransform;
	float DeltaTime = 0.0f;
	float DipElapsed = 1.0e6f;
	int32 SwingingGroup = INDEX_NONE;
	int32 LastSteppedGroup = 1;
	FVector SmoothedVelocity = FVector::ZeroVector;   // 월드 cm/s (평면)
	float SmoothedYawRate = 0.0f;                     // deg/s
	bool bMovingLatched = false;
	TArray<FTerGaitLegState> PublishedStates;   // 평가 스레드가 쓰고 PreUpdate(게임 스레드)가 읽는다
	TWeakObjectPtr<UTerGaitStateComponent> StateComponent;
	// PreUpdate(게임 스레드)에서 상태 컴포넌트의 공격 다리 지정을 복사해 둔다.
	int32 AttackLeg = INDEX_NONE;
	FVector AttackTargetWorld = FVector::ZeroVector;
	TArray<int32> ReturnLegs;   // 상태 컴포넌트의 ReturnLegHome 요청(PreUpdate에서 복사, 평가에서 비운다)
	int32 AttackSerial = 0;       // 상태 컴포넌트의 공격 다리 해제 횟수(PreUpdate에서 복사)
	int32 SeenAttackSerial = 0;   // 평가에서 마지막으로 본 값
	bool bLookedUpStateComponent = false;
	bool bHasLastComponent = false;
};
