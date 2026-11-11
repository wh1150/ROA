#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerRideAimComponent.generated.h"

class UAnimInstance;

/**
 * 탑승 중 조준 상태를 애님 BP에 알린다(검을 상하좌우로 꺾는 포즈용).
 * 탑승 어빌리티가 값을 채운다. 캐릭터에 미리 붙여 두면 그대로 쓰고, 없으면 탑승 중에만 생긴다.
 */
UCLASS(BlueprintType, ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerRideAimComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerRideAimComponent();

	/** 드론에 올라타 조종 중인가(올라타는 중·던지는 중 포함). */
	UPROPERTY(BlueprintReadOnly, Category="Ride")
	bool bRiding = false;

	/** 동력을 잃은 드론을 조종할 수 있는 상태(검이 꽂힌 뒤). */
	UPROPERTY(BlueprintReadOnly, Category="Ride")
	bool bSteering = false;

	/** 던지는 동작 중. */
	UPROPERTY(BlueprintReadOnly, Category="Ride")
	bool bThrowing = false;

	/** 마우스로 조준한 방향(월드). */
	UPROPERTY(BlueprintReadOnly, Category="Ride")
	FRotator AimRotation = FRotator::ZeroRotator;

	/** 드론 기수 대비 조준의 좌우 차이(도). 양수는 오른쪽. 칼을 꺾는 정도에 쓴다. */
	UPROPERTY(BlueprintReadOnly, Category="Ride")
	float AimYawDelta = 0.0f;

	/** 드론 기수 대비 조준의 상하 차이(도). 양수는 위. */
	UPROPERTY(BlueprintReadOnly, Category="Ride")
	float AimPitchDelta = 0.0f;

	/** 게임 스레드의 애님 BP Update에서 읽고, AnimGraph에는 복사된 값만 전달한다. */
	UFUNCTION(BlueprintCallable, Category="Ride", meta=(DefaultToSelf="Animation"))
	static void GetSteeringPose(UAnimInstance* Animation, bool& bActive, float& Yaw, float& Pitch);

	void UpdateSteeringPose(const FRotator& AimDelta, float DeltaSeconds);
	void Reset();

private:
	FVector2D SteeringPose = FVector2D::ZeroVector;
};
