#include "Character/TerCharacter.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Camera/Mode/TerCameraMode_Focus.h"
#include "Camera/TerCameraTags.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Player/Combat/TerPlayerCombatStateComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerTags.h"

#if !UE_BUILD_SHIPPING
namespace TerCharacter_CameraPrivate
{
	FAutoConsoleCommandWithWorldAndArgs CCmdTerSetCombatState(
		TEXT("Ter.Debug.SetCombatState"),
		TEXT("Overrides the first local player's combat state. Usage: Ter.Debug.SetCombatState 0|1|reset"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
			ATerCharacter* Character = PlayerController ? Cast<ATerCharacter>(PlayerController->GetPawn()) : nullptr;
			if (!Character)
			{
				return;
			}

			const bool bEnabled = Args.IsEmpty() || !Args[0].Equals(TEXT("reset"), ESearchCase::IgnoreCase);
			const bool bInCombat = Args.IsEmpty() || Args[0].ToBool();
			Character->GetPlayerCombatStateComponent()->SetDebugCombatOverride(bEnabled, bInCombat);
		}));
}
#endif

TSubclassOf<UTerCameraMode> ATerCharacter::GetPingCameraModeClass() const
{
	return PingCameraModeClass;
}

TSubclassOf<UTerCameraMode_Focus> ATerCharacter::GetDeathCameraModeClass() const
{
	return DeathCameraModeClass;
}

void ATerCharacter::InitializeCameraPolicy()
{
	if (bCameraPolicyInitialized)
	{
		return;
	}

	bCameraPolicyInitialized = true;
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
		CameraCombatStateListener = Messages.RegisterListener(
			TerPlayerTags::Message_CombatState, this, &ThisClass::OnCameraCombatStateMessage);
		CameraActionStateListener = Messages.RegisterListener(
			TerPlayerTags::Message_Player_ActionStateChanged, this, &ThisClass::OnCameraActionStateMessage);
	}

	FTerCombatStateMessage CombatState;
	CombatState.Instigator = this;
	CombatState.bInCombat = PlayerCombatStateComponent->IsInCombat();
	OnCameraCombatStateMessage(TerPlayerTags::Message_CombatState, CombatState);

	UTerCharacterMovementComponent* Movement = GetTerCharacterMovement();
	CameraSprintStateListener = Movement->OnSprintStateChanged.AddUObject(this, &ThisClass::OnCameraSprintStateChanged);
	OnCameraSprintStateChanged(Movement->IsSprintStateActive());

	const UTerPlayerAbilitySystemComponent* AbilitySystem = GetTerAbilitySystemComponent();
	CameraComponent->SetCameraStateActive(this, TerCameraTags::Profile_Combat_Player_Charge,
		AbilitySystem && AbilitySystem->HasMatchingGameplayTag(TerPlayerTags::State_Action_Charge));
}

void ATerCharacter::UninitializeCameraPolicy()
{
	bCameraPolicyInitialized = false;
	CameraCombatStateListener.Unregister();
	CameraActionStateListener.Unregister();
	GetTerCharacterMovement()->OnSprintStateChanged.Remove(CameraSprintStateListener);
	CameraSprintStateListener.Reset();

	CameraComponent->RemoveCameraRequest(CombatCameraRequest);
	CameraComponent->SetCameraStateActive(this, TerCameraTags::Profile_Combat_Player_Charge, false);
	CameraComponent->SetCameraStateActive(this, TerCameraTags::Profile_NonCombat_Player_Sprint, false);
}

void ATerCharacter::OnCameraCombatStateMessage(FGameplayTag Channel, const FTerCombatStateMessage& Message)
{
	if (Message.Instigator != this)
	{
		return;
	}

	if (Message.bInCombat && !CombatCameraRequest.IsValid())
	{
		CombatCameraRequest = CameraComponent->PushCameraRequest(CombatCameraModeClass, TerCameraTags::Request_Combat);
	}
	else if (!Message.bInCombat)
	{
		CameraComponent->RemoveCameraRequest(CombatCameraRequest);
	}
}

void ATerCharacter::OnCameraActionStateMessage(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message)
{
	if (Message.Character != this)
	{
		return;
	}

	CameraComponent->SetCameraStateActive(this, TerCameraTags::Profile_Combat_Player_Charge,
		Message.State == TerPlayerTags::State_Action_Charge);
}

void ATerCharacter::OnCameraSprintStateChanged(bool bActive)
{
	CameraComponent->SetCameraStateActive(this, TerCameraTags::Profile_NonCombat_Player_Sprint, bActive);
}
