#pragma once

#include "Engine/DataAsset.h"
#include "Character/BodyPart/TerWingSeat.h"
#include "TerBodyPartDefinition.generated.h"

class UAnimInstance;
class USkeletalMesh;
class UStaticMesh;

// 꼬리 균형 보정(시각 전용). 단위: 가속은 100 cm/s^2당 도, 회전은 (도/초)당 도, 기울기는 도당 도.
USTRUCT(BlueprintType)
struct FTerTailBalanceSettings
{
	GENERATED_BODY()

	// 앞으로 가속하면 꼬리 끝을 든다(+), 옆 가속은 반대쪽으로 민다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float AccelWeight = 1.5f;

	// 우회전하면 꼬리 끝을 왼쪽으로, 좌회전하면 오른쪽으로.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float TurnWeight = 0.06f;

	// 몸이 앞으로 기운 변화량(느린 기준값을 뺀 값)만큼 꼬리 끝을 든다. 1.0이면 정지 애니메이션의 뒤로 젖힘(-12°)이
	// 앞부분을 17°까지 흔들어 정착이 늦었다(PIE 2026-11-11).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float LeanWeight = 0.6f;

	// 0이면 진행 방향 기준 절대 목표, 1이면 골반을 그대로 따라감. 두 방향을 보간한다(더하지 않음).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail", meta=(ClampMin="0", ClampMax="1"))
	float BaseFollowPelvis = 0.3f;

	// 달릴수록 꼬리를 든다: SpeedLiftDeg * clamp(수평 속도 / 450, 0, 1). 0이면 끔(설계 6장 "속도 비례로 약간 들기").
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float SpeedLiftDeg = 0.f;

	// 공중에서 드는 각도, 착지 순간 내리는 각도(음수).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float AirPitch = 15.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float LandPitch = -12.f;

	// 신호 필터 시정수(초).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float AccelFilterTime = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float LeanBaselineTime = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float OutputFilterTime = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float AirBlendTime = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float LandDecayTime = 0.4f;
};

// 꼬리 앞부분(kinematic) 방향 한계. 골반을 따라간 방향 기준의 타원 원뿔: (p/Pmax)^2 + (y/MaxSide)^2 <= 1,
// Pmax는 위로 들 때 MaxUp, 아래(다리 쪽)로 내릴 때 MaxDown. Blender가 레스트 포즈에서 몸 충돌체에 닿기 직전 각도를 잰다.
USTRUCT(BlueprintType)
struct FTerTailLimits
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float MaxUpDeg = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float MaxDownDeg = 15.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float MaxSideDeg = 30.f;
};

// 꼬리 Physics Asset 저작 값. 런타임이 아니라 에디터 스크립트(EllieRigLoop.py)가 PA를 만들 때 읽는다.
USTRUCT(BlueprintType)
struct FTerTailPhysicsSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float DriveStiffnessRoot = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float DriveStiffnessTip = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float DriveDamping = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float SwingLimitDeg = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float TwistLimitDeg = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float LinearDrag = 0.5f;

	// RigidBody 노드의 중력 배율(1 = 월드 중력). 1보다 작으면 노드의 Override World Gravity로 (0,0,-980*배율)을 쓴다.
	// 꼬리의 "근육 긴장": 체인이 자기 무게로 축 처지지 않게 한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float GravityScale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	float FixedTimeStep = 1.f / 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	int32 PositionIterations = 16;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	int32 VelocityIterations = 4;
};

/**
 * 캐릭터에 따로 붙이는 시각 파츠(꼬리 등) 하나. UTerBodyPartComponent가 슬롯별로 메시 컴포넌트를 만들어 몸 메시에 붙인다.
 * 메시는 몸과 같은 스켈레톤(SK_Ellie)을 쓰고, 애님 블루프린트가 몸 포즈를 복사한 뒤 자기 본만 움직인다.
 */
UCLASS(BlueprintType)
class TERGAME_API UTerBodyPartDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	FName Slot = TEXT("Tail");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	TSoftObjectPtr<USkeletalMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	TSoftClassPtr<UAnimInstance> AnimClass;

	// 붙일 몸 메시 컴포넌트 이름. 비우면 PresentationMesh 태그 메시(없으면 캐릭터 메시).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	FName AttachComponentName;

	// 비어 있으면 몸 메시 원점에 붙는다(꼬리). 지정하면 그 몸 뼈에 붙고, 상대 변환 = 그 뼈 레퍼런스(컴포넌트 공간)의 역:
	// 파츠 메시가 몸과 같은 컴포넌트 공간으로 익스포트돼 있으면 레퍼런스 자세에서 정확히 겹치고 이후 그 뼈를 따라간다(날개 = spine_03).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	FName AttachBoneName;

	// 스태틱 메시 파츠(외형 스태틱 포인트의 액세서리, 2026-11-25). Mesh가 비고 이것이 있으면 UStaticMeshComponent로 붙인다.
	// 붙는 뼈는 장착한 포인트의 뼈(UTerBodyPartComponent::Points), 없으면 AttachBoneName, 그것도 없으면 몸 메시 원점.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart|Static")
	TSoftObjectPtr<UStaticMesh> StaticMesh;

	// 스태틱 메시의 붙는 뼈 기준 상대 변환. 리그 루프가 Blender 레스트 자세에서 계산해 쓴다(머리띠 = head 뼈 레퍼런스의 역).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart|Static")
	FTransform AttachTransform = FTransform::Identity;

	// 몸 메시의 라이팅 채널을 복사한다. 무릎 장비는 예전 EllieGear처럼 캐릭터 조명 채널(0+1)을 쓰고, 날개·꼬리·머리띠는 기존대로 0번만.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BodyPart")
	bool bCopyBodyLightingChannels = false;

	// 체인 본 접두사(예: tailA_), 부모 본, 앞부분 kinematic 본 수. 변형마다 고정한다.
	// 이 날개에서 칼 거치를 캐릭터 기본값(UTerWingMountComponent::Seats) 대신 이 값으로(사용자 2026-11-30 "날개마다 검 수납 각").
	// AnchorName(Stowed_Weapon1 = 카타나, Stowed_Weapon2 = 대검)으로 맞추고, 없는 칼은 기본값. PIE 중에 고쳐도 다음 틱에 반영된다
	// (BoneName·bLeft를 바꾸면 앵커가 그 뼈로 옮겨 붙음). 이 구조체의 BackOffset 기본값은 3이니 0이 필요하면 직접 넣을 것.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wing")
	TArray<FTerWingSeat> WingSeats;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	FString ChainPrefix = TEXT("tailA_");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	FName ParentBone = TEXT("pelvis");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	int32 ChainLength = 8;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	int32 KinematicCount = 3;

	// 꼬리 처짐 θ(도): 꼬리 전체를 뿌리(앞부분 kinematic 본) 기준으로 아래로 내린다. + = 아래로 처짐, - = 위로 듦.
	// 균형 보정과 Limits 원뿔은 이 자세를 기준으로 더해진다. PIE 중에 바꿔도 다음 프레임에 반영된다.
	// 크게 내리면 꼬리 뿌리가 몸·치마에 묻힐 수 있다(앞부분은 몸 충돌을 보지 않음).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail", meta=(UIMin="-45", UIMax="60", ClampMin="-80", ClampMax="80"))
	float DroopDeg = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	FTerTailBalanceSettings Balance;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	FTerTailLimits Limits;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	FTerTailPhysicsSettings Physics;

	// 애님 그래프 노드 LOD 임계값(노드는 현재 LOD <= 임계값일 때 실행). 에디터 스크립트가 ABP 노드에 쓴다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	int32 ControlRigLODThreshold = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tail")
	int32 RigidBodyLODThreshold = 0;
};
