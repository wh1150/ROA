#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "UObject/Interface.h"
#include "TerRideable.generated.h"

class UAnimMontage;
class UCurveFloat;
class USceneComponent;
class UTerCameraMode;
class UTerGameplayAbility_RideDrone;

/** 탑승이 끝난 이유. */
UENUM()
enum class ETerRideEndReason : uint8
{
	/** 던져졌다. */
	Thrown,
	/** 바닥에 닿았다. */
	Grounded,
	/** 탑승물이 사라졌다(풀 회수, 레벨 종료 등). */
	Destroyed,
	/** 탑승자 쪽에서 끊었다(피격, 사망, 어빌리티 취소 등). */
	Interrupted
};

DECLARE_MULTICAST_DELEGATE_OneParam(FTerRideEndedDelegate, ETerRideEndReason);

UINTERFACE()
class TERGAME_API UTerRideable : public UInterface
{
	GENERATED_BODY()
};

/**
 * 플레이어가 점프 공격으로 올라탈 수 있는 대상.
 * 탑승 종료는 어느 쪽에서 시작하든 EndRide → OnRideEnded 한 경로로 정리된다.
 * 탑승자 쪽이 끊을 때는 EndRide(Interrupted)를, 탑승물이 끝낼 때는 OnRideEnded 방송만 하면 된다.
 */
class TERGAME_API ITerRideable
{
	GENERATED_BODY()

public:
	/** 지금 올라탈 수 있는 상태인가(이미 탑승 중이면 false). */
	virtual bool CanBeRidden(const AActor* Rider) const = 0;

	/** 탑승을 시작한다. 실패하면 false. 성공하면 탑승물은 피격·락온 대상에서 빠지고 당황 상태가 된다. */
	virtual bool BeginRide(AActor* Rider) = 0;

	/** 탑승자가 올라타기 연출을 마치고 탑승물에 붙었다(검이 꽂히기 전). */
	virtual void NotifyRiderMounted() {}

	/** 머리에 검이 꽂혔다. 탑승물이 동력을 잃고 탑승자 조종 상태로 넘어간다. */
	virtual void NotifySwordPlanted(const FVector& SwordGripLocation) = 0;

	/** 탑승자 쪽에서 탑승을 끊는다. 이미 끝났거나 끝나는 중이면 무시한다. OnRideEnded가 방송된다. */
	virtual void EndRide(ETerRideEndReason Reason) = 0;

	/** 탑승이 끝날 때 방송(탑승물이 시작했든 EndRide로 시작했든). 탑승자는 여기서 정리한다. */
	virtual FTerRideEndedDelegate& GetOnRideEnded() = 0;

	/** 탑승자를 붙일 컴포넌트·소켓·상대 변환. */
	virtual USceneComponent* GetRideAnchor(FName& OutSocket, FTransform& OutRelative) const = 0;

	/** 탑승 세션에 사용할 BP 어빌리티 클래스. */
	virtual TSubclassOf<UTerGameplayAbility_RideDrone> GetRideAbilityClass() const { return nullptr; }

	/** 올라탈 때 탑승자가 재생할 몽타주(없으면 포물선 이동만). */
	virtual UAnimMontage* GetRideMountMontage() const { return nullptr; }

	/** 올라타기·차기 연출 카메라 모드(Ter.Camera.Profile.Ride.Mount/Kick 샷). 없으면 연출 카메라를 쓰지 않는다. */
	virtual TSubclassOf<UTerCameraMode> GetRideCameraMode() const { return nullptr; }

	/** 올라타는 동안의 전역 시간 배율(가로축: 올라타기 몽타주 시간 초, 세로축: 배율). 착지할 때까지 적용한다. */
	virtual const UCurveFloat* GetRideMountTimeDilationCurve() const { return nullptr; }

	/** 차기(던지기) 동안의 전역 시간 배율(가로축: 차기 몽타주 시간 초, 세로축: 배율). 드론을 차는 순간까지 적용한다. */
	virtual const UCurveFloat* GetRideThrowTimeDilationCurve() const { return nullptr; }

	/** 탑승자가 조준하는 방향(월드 회전). 조종 가능한 동안 매 틱 전달된다. */
	virtual void SetRideAim(const FRotator& AimRotation) = 0;

	/** 탑승자가 이동 입력(WASD)으로 고른 추락 방향(월드 수평 단위 벡터, 입력이 없으면 0). 조종 가능한 동안 매 틱 전달된다. */
	virtual void SetRideFallSteer(const FVector& WorldDirection) {}

	/** 탑승물이 지금 실제로 바라보는 방향(월드). 흔들림·회전 지연이 반영된 값이라, 탑승자의 카메라가 이를 따라 본다. */
	virtual FRotator GetRideLookRotation() const = 0;

	/** 마지막으로 화면에 표시한 조준 레이저의 월드 끝점. */
	virtual bool TryGetRideAimPoint(FVector& OutPoint) const = 0;

	/** 지금 던질 수 있는 상태인가(검이 꽂혀 조종 가능한 상태). */
	virtual bool CanBeThrown() const = 0;

	/** 탑승자가 던지기(차기)를 시작했다. 날아가기 전까지 제자리에서 기다린다(흔들림만). */
	virtual void BeginThrowWindup() {}

	/**
	 * 차기를 시작하는 순간 조준점(AimPoint)으로 날리면 막타가 되는지 판정하고, 그렇다면 결과를 확정해 둔다.
	 * true면 탑승자가 막타 연출 카메라를 띄운다. 평소 차기는 연출 카메라 없이 진행한다.
	 */
	virtual bool LockRideFinisher(const FVector& AimPoint) { return false; }

	/** Direction 방향으로 던진다. 성공하면 탑승이 EndRide(Thrown)로 끝난다. */
	virtual bool ThrowFromRide(const FVector& Direction) = 0;

	/** 던질 때 탑승자가 재생할 몽타주(없으면 타이머만으로 진행). */
	virtual UAnimMontage* GetRideThrowMontage() const { return nullptr; }
};
