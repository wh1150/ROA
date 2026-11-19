#pragma once

#include "Animation/AnimInstance.h"
#include "Character/BodyPart/TerBodyPartDefinition.h"
#include "TerTailAnimInstance.generated.h"

class USkeletalMeshComponent;
struct FAnimNode_RigidBody;

/**
 * 꼬리 끝 칼집의 무게(사용자 2026-11-13: 칼집이 붙어 있으면 무게를 반영해 꼬리가 급격히 움직이지 않게, 몸 뚫림 방지).
 * 값은 전부 하중 1(두 칼이 다 꽂히고 칼집이 다 보임) 기준이다. 하중 0이면 효과가 없다.
 */
USTRUCT(BlueprintType)
struct FTerTailLoadResponse
{
	GENERATED_BODY()

	// 꼬리 앞부분 출력 필터에 더하는 시정수(초): OutputFilterTime + 이 값 * 하중.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Load", meta=(ClampMin="0.0"))
	float ExtraOutputFilterTime = 0.15f;

	// 꼬리 앞부분 방향이 바뀌는 최대 속도(도/초, pitch·yaw 합친 벡터). 하중 a에서는 이 값 / a. 0 = 제한 없음.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Load", meta=(ClampMin="0.0"))
	float MaxFrontRateDeg = 180.0f;

	// RigidBody 노드 Sim Space Settings의 한계(하중 1일 때). 몸이 급히 돌거나 출발·정지할 때 꼬리에 들어가는 관성을 줄인다.
	// 하중 a에서는 1 / Lerp(1/원래값, 1/이 값, a). 원래값보다 커지지는 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Load", meta=(ClampMin="0.0"))
	float MaxAngularVelocity = 6.0f;  // rad/s

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Load", meta=(ClampMin="0.0"))
	float MaxAngularAcceleration = 60.0f;  // rad/s^2

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Load", meta=(ClampMin="0.0"))
	float MaxLinearAcceleration = 1500.0f;  // cm/s^2
};

/**
 * 꼬리 파츠의 균형 신호(시각 전용). 게임 스레드는 몸 메시 값만 복사하고, 워커 스레드가 진행 방향 좌표계에서
 * 가속·회전·기울기 변화를 계산해 꼬리 앞부분(kinematic)의 목표 방향을 정한다.
 *
 * 좌표: 꼬리 컴포넌트는 몸 메시에 위치 0으로 붙는다(컴포넌트 공간 = 몸 메시 컴포넌트 공간). +Y = 캐릭터 앞,
 * +X = 캐릭터 왼쪽(Blender .l), +Z = 위. 진행 방향 = 복사된 root 본 yaw로 돌린 +Y.
 * 출력 FrontRotation(컴포넌트 공간, 축 * 각도(도))은 "골반을 따라간 현재 방향 -> 목표 방향" 회전이고,
 * CR_Ellie_Tail이 앞부분 본들에 비율로 나눠 적용한다. 동역학(흔들림)은 RigidBody 한 곳에만 있다.
 */
UCLASS(Transient, Blueprintable)
class TERGAME_API UTerTailAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// 장착 때 UTerBodyPartComponent가 부른다: 설정 복사, 몸 메시 지정, 중립 방향 계산.
	void InitFromDefinition(const UTerBodyPartDefinition* Definition, USkeletalMeshComponent* InBody);

	// 칼집 하중(0..1)과 반응. UTerTailSheathComponent가 게임 스레드에서 매 틱 부른다(다음 애니메이션 업데이트에 반영).
	void SetSheathLoad(float Alpha, const FTerTailLoadResponse& Response);

	// 컨트롤 리그 입력: 컴포넌트 공간 회전 벡터(단위 축 * 도).
	UPROPERTY(BlueprintReadOnly, Category="Tail")
	FVector FrontRotation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	FTerTailBalanceSettings Balance;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	FTerTailLimits Limits;

	// 꼬리 처짐 θ(도, + = 아래). 장착한 DA의 DroopDeg를 매 프레임 복사한다(PIE 중 DA 수정이 바로 보이게).
	// 여기서 바꾸지 말고 DA(DA_Ellie_Tail<V>)의 DroopDeg를 바꾼다.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Tail")
	float DroopDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	FString ChainPrefix = TEXT("tailA_");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	int32 KinematicCount = 3;

	// 꼬리 뿌리의 부모 본(DA ParentBone). "골반을 따라간 방향"은 이 본의 회전을 따른다. 없으면 pelvis.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	FName ParentBone = TEXT("pelvis");

	// 검증용: 켜면 보정 대신 이 각도(도)를 쓴다(한계 무시). +Pitch = 끝을 위로, +Yaw = 끝을 캐릭터 오른쪽으로.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tail|Debug")
	bool bOverride = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tail|Debug")
	float OverridePitch = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Tail|Debug")
	float OverrideYaw = 0.f;

	// 디버그 출력(도, cm/s^2). Pitch/Yaw는 골반을 따라간 방향 대비 최종 목표.
	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	float OutPitch = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	float OutYaw = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	float AccelForward = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	float AccelRight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	float YawRateDeg = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	float LeanDeltaDeg = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	float PelvisPitchDeltaDeg = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	float SpeedLiftNowDeg = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	float AirAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	float LandAlpha = 0.f;

	// 컴포넌트 공간 단위 방향: 중립(절대), 골반 추종, 최종 목표.
	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	FVector NeutralDirection = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	FVector FollowDirection = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	FVector TargetDirection = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	int32 ResetCount = 0;

	// 칼집 하중(0..1)과 앞부분 방향 변화 속도(도/초, 제한 후).
	UPROPERTY(BlueprintReadOnly, Category="Tail|Load")
	float SheathLoad = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Load")
	float FrontRateDeg = 0.f;

	// RigidBody 노드 확인값(첫 노드): 찾은 노드 수, 원래 MaxAngularVelocity, 마지막에 쓴 값, 쓰기 전에 다시 읽은 값.
	UPROPERTY(BlueprintReadOnly, Category="Tail|Load")
	int32 RbNodeCount = 0;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Load")
	float RbBaseMaxAngularVelocity = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Load")
	float RbWritten = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Load")
	float RbReadBack = 0.f;

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	int32 UpdateCount = 0;

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;

private:
	void ComputeNeutral();
	void ResetFilters();
	void ApplyLoadToRigidBody();

	// 칼집 하중: 칼집 컴포넌트가 쓰고(Pending), 게임 스레드 업데이트가 워커용으로 복사한다.
	float PendingLoad = 0.f;
	FTerTailLoadResponse PendingResponse;
	float WorkerLoad = 0.f;
	FTerTailLoadResponse WorkerResponse;
	bool bRbCached = false;
	TArray<FAnimNode_RigidBody*> RbNodes;
	TArray<FVector> RbBase;  // CDO 값: X MaxAngularVelocity, Y MaxAngularAcceleration, Z MaxLinearAcceleration

	TWeakObjectPtr<USkeletalMeshComponent> Body;
	TWeakObjectPtr<const UTerBodyPartDefinition> SourceDefinition;

	// game-thread copies (read by the worker)
	bool bHaveInput = false;
	FVector BodyLocation = FVector::ZeroVector;
	FQuat BodyQuat = FQuat::Identity;
	float RootYawDeg = 0.f;
	FQuat PelvisCS = FQuat::Identity;  // rotation of the follow bone (ParentBone, else pelvis)
	FVector PelvisPos = FVector::ZeroVector;  // lean signal: pelvis -> spine_03
	float HorizontalSpeed = 0.f;
	FVector SpinePos = FVector::ZeroVector;
	bool bFalling = false;
	bool bResetFromGameThread = false;

	// reference data
	bool bHaveNeutral = false;
	FVector NeutralRef = FVector(0, -1, 0);  // ref-pose direction of the last front bone, component space
	FQuat PelvisRefCS = FQuat::Identity;  // ref rotation of the follow bone
	FName FollowBone = TEXT("pelvis");     // ParentBone if the mesh has it, else pelvis

	// worker filter state
	bool bFilterInit = false;
	FVector PrevLocation = FVector::ZeroVector;
	FVector PrevVelocity = FVector::ZeroVector;
	bool bHavePrevVelocity = false;
	FQuat PrevBodyQuat = FQuat::Identity;
	float PrevRootYawDeg = 0.f;
	FVector2D AccelFiltered = FVector2D::ZeroVector;
	float LeanBaselineDeg = 0.f;
	float PitchFiltered = 0.f;
	float YawFiltered = 0.f;
	float LandTimer = 0.f;
	bool bWasFalling = false;
	bool bRequestPhysicsReset = false;  // worker -> next game-thread update

	double LastGameUpdateTime = -1.0;
};
