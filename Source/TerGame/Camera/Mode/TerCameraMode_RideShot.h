#pragma once

#include "Camera/Mode/TerCameraMode.h"
#include "GameplayTagContainer.h"
#include "TerCameraMode_RideShot.generated.h"

/** 한 시점의 카메라 배치. 시간은 요청이 들어온 뒤의 게임 시간이다(슬로우모션이면 함께 느려진다). */
USTRUCT(BlueprintType)
struct FTerRideShotKey
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot", meta=(ClampMin="0.0", Units="s"))
	float Time = 0.0f;

	/** 초점에서 카메라로 향하는 수평 방향. 샷 기준 방향 대비 각도이며 위에서 보아 시계 방향이 +다.
	 * 0이면 기준 방향 쪽(캐릭터의 앞), 180이면 뒤. 360을 넘기거나 음수로 여러 바퀴·회전 방향을 표현한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot", meta=(Units="deg"))
	float OrbitYaw = 180.0f;

	/** 초점에서 카메라로 향하는 높이 각. +면 위에서 내려다보고, -면 아래에서 올려다본다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot", meta=(ClampMin="-89.0", ClampMax="89.0", Units="deg"))
	float OrbitPitch = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot", meta=(ClampMin="10.0", Units="cm"))
	float Distance = 350.0f;

	/** 바라보는 점을 캐릭터에서 요청 대상(드론) 쪽으로 옮기는 정도. 0이면 캐릭터, 1이면 대상. 둘을 함께 담을 때 쓴다.
	 * 카메라는 언제나 캐릭터 주위를 돌고, 이 값은 시선에만 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot", meta=(ClampMin="0.0", ClampMax="1.0"))
	float TargetFocusWeight = 0.0f;

	/** 궤도 기준 방향을 샷 기준 방향에서 "캐릭터→대상" 방향으로 옮기는 정도. 1이면 대상이 움직이는 대로 카메라 각도가 따라간다
	 * (예: OrbitYaw 160이면 캐릭터 뒤 비스듬한 자리에서 날아가는 드론을 본다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot", meta=(ClampMin="0.0", ClampMax="1.0"))
	float TrackTargetWeight = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot", meta=(ClampMin="5.0", ClampMax="170.0"))
	float FieldOfView = TER_CAMERA_DEFAULT_FOV;
};

/** 샷의 궤도 각도가 기준으로 삼는 방향. */
UENUM(BlueprintType)
enum class ETerRideShotReference : uint8
{
	/** 요청 대상(드론)이 바라보는 방향. */
	TargetYaw,
	/** 캐릭터가 바라보는 방향. */
	CharacterYaw
};

/** 시간에 따라 궤도를 도는 연출 샷. 기준 방향은 요청이 들어온 순간에 한 번 정한다. */
USTRUCT(BlueprintType)
struct FTerRideShot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot")
	ETerRideShotReference Reference = ETerRideShotReference::CharacterYaw;

	/** 첫 키를 요청 순간의 실제 카메라 위치로 바꿔 끊김 없이 출발한다(첫 키의 각도 쪽으로 회전 방향을 맞춘다). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot")
	bool bStartFromCurrentView = true;

	/** 카메라 위치가 캐릭터를 따라가는 속도. 작을수록 뒤늦게 따라온다. 0이면 지연 없음.
	 * 시선은 지연 없이 맞추므로 지연이 있어도 피사체는 화면 안에 남는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot", meta=(ClampMin="0.0"))
	float FocusLagSpeed = 0.0f;

	/** 캐릭터 피벗(눈높이) 기준 초점 높이 보정. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot", meta=(Units="cm"))
	float FocusHeightOffset = 0.0f;

	/** 시간순 키. 마지막 키 이후에는 그 자세를 유지한다. bFollowTargetLook이면 쓰지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot", meta=(EditCondition="!bFollowTargetLook"))
	TArray<FTerRideShotKey> Keys;

	/** 키 대신 대상(드론)이 지금 실제로 바라보는 방향을 매 프레임 따라간다(조종 중 어깨 너머 시점). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot|Follow")
	bool bFollowTargetLook = false;

	/** 캐릭터 위치 기준 카메라 위치. 대상이 바라보는 수평 방향 기준(X 앞, Y 오른쪽, Z 위). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot|Follow", meta=(EditCondition="bFollowTargetLook", Units="cm"))
	FVector FollowOffset = FVector(-114.0, 77.0, -13.0);

	/** 대상이 바라보는 방향에 더하는 카메라 회전(피치·요). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot|Follow", meta=(EditCondition="bFollowTargetLook"))
	FRotator FollowRotationOffset = FRotator(-8.4, -4.8, 0.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot|Follow", meta=(EditCondition="bFollowTargetLook", ClampMin="5.0", ClampMax="170.0"))
	float FollowFieldOfView = 90.0f;

	/** 같은 모드의 다른 샷에서 이 샷으로 넘어올 때 섞는 시간. 0이면 바로 바뀐다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Shot", meta=(ClampMin="0.0", Units="s"))
	float BlendInTime = 0.0f;

	float GetDuration() const { return Keys.Num() > 0 ? Keys.Last().Time : 0.0f; }
	bool IsValidShot() const { return bFollowTargetLook || Keys.Num() > 0; }
};

/**
 * 탑승·차기 연출용 카메라. 이기고 있는 요청의 프로필로 샷을 고르고, 요청 순간부터의 게임 시간에 따라
 * 캐릭터(와 요청 대상) 주위를 궤도로 돈다. 이 모드가 위에 있는 동안 컨트롤 회전을 덮어쓰므로 시점 입력은 먹지 않는다.
 * 샷 값은 이 클래스를 부모로 한 블루프린트에서 조절한다.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraMode_RideShot : public UTerCameraMode
{
	GENERATED_BODY()

public:
	UTerCameraMode_RideShot();

	virtual void OnActivation() override;
	virtual bool HasProfile(FGameplayTag ProfileTag) const override;

	/** 프로필 샷의 길이(마지막 키 시각). 없으면 0. */
	float GetShotDuration(FGameplayTag ProfileTag) const;
	/** 차기 샷이 중간에 끝나도, 마지막 키의 시선을 평소 카메라의 복귀 방향으로 넘긴다. */
	void PrepareKickReturn();

	/** 탑승(Ride.Mount)·조종(Ride.Steer)·차기(Ride.Kick) 기본 샷(Ter.Camera.Profile.*). Shots에 같은 프로필이 없으면 이것을 쓴다.
	 * 블루프린트의 Shots를 채울 때 출발점으로 쓴다. */
	UFUNCTION(BlueprintPure, Category="Ter|Camera")
	static FTerRideShot MakeDefaultShot(FGameplayTag ProfileTag);

protected:
	virtual void UpdateView(float DeltaTime) override;

	/** 요청 프로필별 샷. */
	UPROPERTY(EditDefaultsOnly, Category="Ride Shot", meta=(Categories="Ter.Camera.Profile"))
	TMap<FGameplayTag, FTerRideShot> Shots;

private:
	friend class FTerDroneKickCameraReturnTest;
	/** Shots에 있으면 그것을, 없으면 기본 샷을 OutShot에 담는다. 둘 다 없으면 false. */
	bool ResolveShot(FGameplayTag ProfileTag, FTerRideShot& OutShot) const;
	void StartShot(const FTerRideShot& Shot, int32 RequestId, AActor* Target);
	FTerRideShotKey Evaluate(const FTerRideShot& Shot, float Time) const;
	/** 카메라가 도는 중심(캐릭터 피벗 + 높이 보정). */
	FVector ResolvePivot(const FTerRideShot& Shot) const;

	int32 ActiveRequestId = INDEX_NONE;
	FTerRideShot ActiveShot;
	TWeakObjectPtr<AActor> ShotTarget;
	float Elapsed = 0.0f;
	float ReferenceYaw = 0.0f;
	FVector Focus = FVector::ZeroVector;
	FVector LastTargetLocation = FVector::ZeroVector;
	bool bHasLastTargetLocation = false;
	bool bHasStartKey = false;
	FTerRideShotKey StartKey;

	/** 샷이 바뀔 때 이전 뷰에서 섞는다. 위치는 캐릭터 기준 오프셋으로 들고 있어 캐릭터가 빨리 움직여도 뒤처지지 않는다. */
	bool bShotBlending = false;
	float ShotBlendElapsed = 0.0f;
	float ShotBlendDuration = 0.0f;
	FVector ShotBlendFromOffset = FVector::ZeroVector;
	FRotator ShotBlendFromRotation = FRotator::ZeroRotator;
	float ShotBlendFromFov = TER_CAMERA_DEFAULT_FOV;
};
