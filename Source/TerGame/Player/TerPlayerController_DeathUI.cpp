#include "Player/TerPlayerController.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/LocalPlayer.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "GameModes/TerGameFeatureAction_ActivateTerUI.h"
#include "GameFramework/GameStateBase.h"
#include "UI/Death/TerDeathScreenWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"

void ATerPlayerController::ConfigureDeathScreen(TSubclassOf<UTerDeathScreenWidget> WidgetClass, UObject* ConfigurationOwner)
{
	if (DeathScreenClass != WidgetClass || DeathScreenConfigurationOwner != ConfigurationOwner) RemoveDeathScreen();
	DeathScreenClass = WidgetClass;
	DeathScreenConfigurationOwner = ConfigurationOwner;
	RefreshDeathPresentation();
}

void ATerPlayerController::ClearDeathScreenConfiguration(UObject* ConfigurationOwner)
{
	if (DeathScreenConfigurationOwner != ConfigurationOwner) return;
	StopDeathPresentation();
	DeathScreenClass = nullptr;
	DeathScreenConfigurationOwner.Reset();
}

void ATerPlayerController::RefreshDeathPresentation()
{
	if (!IsLocalController() || IsActorBeingDestroyed()) return;
	if (!DeathScreenConfigurationOwner.IsValid())
	{
		const AGameStateBase* State = GetWorld() ? GetWorld()->GetGameState() : nullptr;
		const UTerExperienceManagerComponent* Experience = State ? State->FindComponentByClass<UTerExperienceManagerComponent>() : nullptr;
		if (Experience && Experience->IsExperienceLoaded())
		{
			for (UGameFeatureAction* Action : Experience->GetCurrentExperienceChecked()->Actions)
			{
				if (UTerGameFeatureAction_ActivateTerUI* UI = Cast<UTerGameFeatureAction_ActivateTerUI>(Action))
				{
					DeathScreenConfigurationOwner = UI;
					DeathScreenClass = UI->GetLoadedDeathScreenClass();
					break;
				}
			}
		}
	}
	UTerPlayerAbilitySystemComponent* ASC = GetTerAbilitySystemComponent();
	if (DeathPresentationASC != ASC)
	{
		if (UTerPlayerAbilitySystemComponent* Previous = DeathPresentationASC.Get())
		{
			Previous->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved).Remove(DeathPresentationHandle);
		}
		DeathPresentationASC = ASC;
		DeathPresentationHandle.Reset();
		if (ASC)
		{
			DeathPresentationHandle = ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved)
				.AddUObject(this, &ThisClass::HandleDeathTagChanged);
		}
	}
	if (!ASC || !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead))
	{
		RemoveDeathScreen();
		return;
	}
	if (IsTransitionInputBlocked() || !GetPawn() || ASC->GetAvatarActor() != GetPawn()) return;
	ClosePauseMenu();
	if (DeathScreen || bDeathScreenPushing || !DeathScreenClass) return;
	UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr;
	if (!Manager || !Manager->IsPolicyInitializedForPlayer(GetLocalPlayer())) return;
	TGuardValue<bool> Guard(bDeathScreenPushing, true);
	UTerDeathScreenWidget* Pushed = Cast<UTerDeathScreenWidget>(
		Manager->PushWidgetForPlayer(GetLocalPlayer(), UITags::UI_Layer_Menu, DeathScreenClass));
	if (!Pushed) return;
	// Activation can synchronously replace the pawn/configuration or remove Dead.
	if (!IsValid(ASC) || GetTerAbilitySystemComponent() != ASC || !ASC->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead)
		|| !DeathScreenClass || IsTransitionInputBlocked())
	{
		Pushed->BeginExit();
		Manager->RemoveWidgetForPlayer(GetLocalPlayer(), UITags::UI_Layer_Menu, Pushed);
		return;
	}
	DeathScreen = Pushed;
}

void ATerPlayerController::HandleDeathTagChanged(FGameplayTag, int32)
{
	RefreshDeathPresentation();
}

void ATerPlayerController::RemoveDeathScreen()
{
	UTerDeathScreenWidget* Previous = DeathScreen;
	DeathScreen = nullptr;
	if (!Previous) return;
	Previous->BeginExit();
	if (UTerUIManagerSubsystem* Manager = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>() : nullptr)
	{
		Manager->RemoveWidgetForPlayer(GetLocalPlayer(), UITags::UI_Layer_Menu, Previous);
	}
	else
	{
		Previous->DeactivateWidget();
		Previous->RemoveFromParent();
	}
}

void ATerPlayerController::StopDeathPresentation()
{
	if (UTerPlayerAbilitySystemComponent* ASC = DeathPresentationASC.Get())
	{
		ASC->RegisterGameplayTagEvent(TerCombatGameplayTags::State_Dead, EGameplayTagEventType::NewOrRemoved).Remove(DeathPresentationHandle);
	}
	DeathPresentationASC.Reset();
	DeathPresentationHandle.Reset();
	RemoveDeathScreen();
}

void ATerPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	RefreshDeathPresentation();
}
