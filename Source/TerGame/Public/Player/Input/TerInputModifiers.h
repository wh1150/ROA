#pragma once

#include "InputModifiers.h"
#include "InputTriggers.h"
#include "TerInputModifiers.generated.h"

/** Applies saved look sensitivity, inversion and radial dead-zone at runtime. */
UCLASS(meta=(DisplayName="Ter User Look Settings"))
class TERGAME_API UTerInputModifierUserLookSettings : public UInputModifier
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Input")
	bool bGamepad = false;

protected:
	virtual FInputActionValue ModifyRaw_Implementation(
		const UEnhancedPlayerInput* PlayerInput,
		FInputActionValue CurrentValue,
		float DeltaTime) override;
};

/** 이동 중에만 카메라 좌우(X) 입력을 줄입니다. 배율은 플레이어 이동 프로필의 MovingLookYawScale을 사용합니다. */
UCLASS(meta=(DisplayName="Ter Movement Look Yaw Scale"))
class TERGAME_API UTerInputModifierMovementLookScale : public UInputModifier
{
	GENERATED_BODY()

protected:
	virtual FInputActionValue ModifyRaw_Implementation(
		const UEnhancedPlayerInput* PlayerInput,
		FInputActionValue CurrentValue,
		float DeltaTime) override;
};

/** Implicit trigger used by the runtime chord mapping context. */
UCLASS(meta=(DisplayName="Ter Chord"))
class TERGAME_API UTerInputTriggerChord : public UInputTrigger
{
	GENERATED_BODY()
public:
	UPROPERTY()
	TArray<FKey> RequiredKeys;

protected:
	virtual ETriggerType GetTriggerType_Implementation() const override { return ETriggerType::Implicit; }
	virtual ETriggerState UpdateState_Implementation(
		const UEnhancedPlayerInput* PlayerInput,
		FInputActionValue ModifiedValue,
		float DeltaTime) override;
};
