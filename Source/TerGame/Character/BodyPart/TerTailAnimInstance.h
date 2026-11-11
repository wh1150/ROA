#pragma once

#include "Animation/AnimInstance.h"
#include "Character/BodyPart/TerBodyPartDefinition.h"
#include "TerTailAnimInstance.generated.h"

class USkeletalMeshComponent;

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

	// 컨트롤 리그 입력: 컴포넌트 공간 회전 벡터(단위 축 * 도).
	UPROPERTY(BlueprintReadOnly, Category="Tail")
	FVector FrontRotation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	FTerTailBalanceSettings Balance;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	FTerTailLimits Limits;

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

	UPROPERTY(BlueprintReadOnly, Category="Tail|Debug")
	int32 UpdateCount = 0;

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;

private:
	void ComputeNeutral();
	void ResetFilters();

	TWeakObjectPtr<USkeletalMeshComponent> Body;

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
