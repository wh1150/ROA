#pragma once

#include "InputModifiers.h"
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

