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
