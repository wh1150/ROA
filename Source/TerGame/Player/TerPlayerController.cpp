#include "Player/TerPlayerController.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "Camera/TerPlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Player/Component/TerCombatComponent.h"
#include "Player/Input/TerInputConfig.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"

ATerPlayerController::ATerPlayerController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PlayerCameraManagerClass = ATerPlayerCameraManager::StaticClass();
}

UAbilitySystemComponent* ATerPlayerController::GetAbilitySystemComponent() const
{
	return GetTerAbilitySystemComponent();
}

UTerAbilitySystemComponent* ATerPlayerController::GetTerAbilitySystemComponent() const
{
	const ATerPlayerState* TerPlayerState = GetPlayerState<ATerPlayerState>();
	return TerPlayerState ? TerPlayerState->GetTerAbilitySystemComponent() : nullptr;
}

void ATerPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent);
	if (!EnhancedInputComponent || !InputConfig)
	{
		return;
	}

	// The PlayerController outlives possessed pawns, so ability actions are bound once.
	for (const FTerInputAction& Action : InputConfig->AbilityInputActions)
	{
		if (Action.InputAction && Action.InputTag.IsValid())
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Started, this, &ThisClass::Input_AbilityInputTagPressed, Action.InputTag);
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Completed, this, &ThisClass::Input_AbilityInputTagReleased, Action.InputTag);
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Canceled, this, &ThisClass::Input_AbilityInputTagReleased, Action.InputTag);
		}
	}

	for (const FTerInputAction& Action : InputConfig->NativeInputActions)
	{
		if (Action.InputAction && Action.InputTag == TerPlayerTags::Input_LockOn)
		{
			EnhancedInputComponent->BindAction(Action.InputAction, ETriggerEvent::Started, this, &ThisClass::Input_LockOn);
		}
	}
}

void ATerPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	AddInputMappings();
}

void ATerPlayerController::OnUnPossess()
{
	RemoveInputMappings();

	Super::OnUnPossess();
}

void ATerPlayerController::AddInputMappings()
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Subsystem || !InputConfig)
	{
		return;
	}

	for (const FTerInputMappingContextAndPriority& Mapping : InputConfig->DefaultMappings)
	{
		if (Mapping.InputMapping)
		{
			Subsystem->AddMappingContext(Mapping.InputMapping, Mapping.Priority);
		}
	}
}

void ATerPlayerController::RemoveInputMappings()
{
	const ULocalPlayer* LocalPlayer = GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Subsystem || !InputConfig)
	{
		return;
	}

	for (const FTerInputMappingContextAndPriority& Mapping : InputConfig->DefaultMappings)
	{
		if (Mapping.InputMapping)
		{
			Subsystem->RemoveMappingContext(Mapping.InputMapping);
		}
	}
}

void ATerPlayerController::Input_AbilityInputTagPressed(FGameplayTag InputTag)
{
	if (UTerAbilitySystemComponent* AbilitySystemComponent = GetTerAbilitySystemComponent())
	{
		AbilitySystemComponent->AbilityInputTagPressed(InputTag);
	}
}

void ATerPlayerController::Input_AbilityInputTagReleased(FGameplayTag InputTag)
{
	if (UTerAbilitySystemComponent* AbilitySystemComponent = GetTerAbilitySystemComponent())
	{
		AbilitySystemComponent->AbilityInputTagReleased(InputTag);
	}
}

void ATerPlayerController::Input_LockOn()
{
	const APawn* ControlledPawn = GetPawn();
	if (UTerCombatComponent* CombatComponent = ControlledPawn ? ControlledPawn->FindComponentByClass<UTerCombatComponent>() : nullptr)
	{
		CombatComponent->ToggleLockOn();
	}
}
