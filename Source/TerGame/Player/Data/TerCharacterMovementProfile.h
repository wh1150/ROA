#pragma once

#include "Engine/DataAsset.h"
#include "Player/Data/TerAnimSpeedMatch.h"
#include "TerCharacterMovementProfile.generated.h"

class UCurveFloat;
class UMaterialInterface;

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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jumping", meta=(ClampMin="0.0", Units="cm/s"))
	float JumpZVelocity = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Jumping", meta=(ClampMin="0.0"))
	float GravityScale = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Just Dodge")
	TObjectPtr<UMaterialInterface> JustDodgeMaterial;

	/** X: normalized reward time (0-1). Y: camera overlay strength (0-1), ending at zero for a smooth fade-out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Just Dodge")
	TObjectPtr<UCurveFloat> JustDodgeStrengthCurve;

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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rotation", meta=(ClampMin="0.0", Units="deg/s"))
	float AttackRotationSpeed = 1080.0f;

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

	/** Time to restore one charge. Zero disables the recharge wait. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash", meta=(ClampMin="0.0", Units="s"))
	float DashRechargeTime = 3.0f;

	/** Speed multiplier over normalized time. A constant value of 1 preserves DashSpeed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dash")
	TObjectPtr<UCurveFloat> DashSpeedCurve;

private:
	void RefreshAnimSpeedMatchPreview();
};
