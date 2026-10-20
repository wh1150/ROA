#include "Player/Input/TerInputModifiers.h"

#include "EnhancedPlayerInput.h"
#include "GameFramework/Pawn.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/TerPlayerController.h"
#include "UI/FrontEnd/TerGameUserSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerInputModifiers)

ETriggerState UTerInputTriggerChord::UpdateState_Implementation(
	const UEnhancedPlayerInput* PlayerInput, const FInputActionValue ModifiedValue, float)
{
	if (!PlayerInput || !IsActuated(ModifiedValue) || RequiredKeys.IsEmpty())
	{
		return ETriggerState::None;
	}
	for (const FKey& Key : RequiredKeys)
	{
		if (!PlayerInput->IsPressed(Key))
		{
			return ETriggerState::None;
		}
	}
	return ETriggerState::Triggered;
}

FInputActionValue UTerInputModifierUserLookSettings::ModifyRaw_Implementation(
	const UEnhancedPlayerInput*, FInputActionValue CurrentValue, float)
{
	const UTerGameUserSettings* Settings = Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings());
	if (!Settings || CurrentValue.GetValueType() != EInputActionValueType::Axis2D)
	{
		return CurrentValue;
	}

	FVector2D Value = CurrentValue.Get<FVector2D>();
	if (bGamepad)
	{
		const float Magnitude = Value.Size();
		const float DeadZone = Settings->GamepadDeadZone;
		Value = Magnitude <= DeadZone
			? FVector2D::ZeroVector
			: Value.GetSafeNormal() * FMath::GetMappedRangeValueClamped(
				FVector2D(DeadZone, 1.f), FVector2D(0.f, 1.f), Magnitude);
		Value *= Settings->GamepadSensitivity;
	}
	else
	{
		Value *= Settings->MouseSensitivity;
	}

	Value.X *= Settings->LookSpeedX * (Settings->bInvertLookX ? -1.f : 1.f);
	Value.Y *= Settings->LookSpeedY * (Settings->bInvertLookY ? -1.f : 1.f);
	return FInputActionValue(Value);
}

FInputActionValue UTerInputModifierMovementLookScale::ModifyRaw_Implementation(
	const UEnhancedPlayerInput* PlayerInput, FInputActionValue CurrentValue, float)
{
	if (!PlayerInput || CurrentValue.GetValueType() != EInputActionValueType::Axis2D)
	{
		return CurrentValue;
	}
	const ATerPlayerController* Controller = Cast<ATerPlayerController>(PlayerInput->GetOuterAPlayerController());
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	const UTerCharacterMovementComponent* Movement = Pawn ?
		Cast<UTerCharacterMovementComponent>(Pawn->GetMovementComponent()) : nullptr;
	if (!Movement || Controller->IsAimingSugetPing())
	{
		return CurrentValue;
	}

	FVector2D Value = CurrentValue.Get<FVector2D>();
	Value.X *= Movement->GetMovingLookYawScale();
	return FInputActionValue(Value);
}

