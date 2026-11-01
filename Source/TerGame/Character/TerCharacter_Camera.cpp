#include "Character/TerCharacter.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Camera/Mode/TerCameraMode_Focus.h"
#include "Camera/TerCameraTags.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Player/Combat/TerCombatMessages.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/TerPlayerActionStateMessage.h"
#include "Player/TerPlayerTags.h"

#if !UE_BUILD_SHIPPING
namespace TerCharacter_CameraPrivate
{
	FAutoConsoleCommandWithWorldAndArgs CCmdTerSetCombatState(
		TEXT("Ter.Debug.SetCombatState"),
		TEXT("Broadcasts a combat state message for the first local player's pawn until a combat component sends it. Usage: Ter.Debug.SetCombatState 0|1"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
			APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
			if (!Pawn || !UGameplayMessageSubsystem::HasInstance(World))
			{
				return;
			}

			FTerCombatStateMessage Message;
			Message.Instigator = Pawn;
			Message.bInCombat = Args.IsEmpty() || Args[0].ToBool();

			UGameplayMessageSubsystem::Get(World).BroadcastMessage(TerPlayerTags::Message_CombatState, Message);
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
