#include "Player/TerPlayerController.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "UI/Death/TerDeathScreenWidget.h"
#include "UI/Death/TerRebootWidget.h"

void ATerPlayerController::RegisterDeathScreen(UTerDeathScreenWidget* Widget)
{
	if (!Widget || Widget->GetOwningPlayer() != this) return;
	if (DeathScreen.Get() != Widget) RemoveDeathScreen();
	DeathScreen = Widget;
	RefreshDeathPresentation();
}

void ATerPlayerController::UnregisterDeathScreen(UTerDeathScreenWidget* Widget)
{
	if (DeathScreen.Get() == Widget)
	{
		RemoveDeathScreen();
		DeathScreen.Reset();
	}
}

void ATerPlayerController::RegisterRebootWidget(UTerRebootWidget* Widget)
{
	if (!Widget || Widget->GetOwningPlayer() != this) return;
	RebootWidget = Widget;
	if (bDeathTransitionPresentation && DeathScreen.IsValid())
	{
		Widget->BeginTransition(ScreenFadeTo > 0.0f, DeathScreen.Get());
		Widget->SetTransitionProgress(ScreenFadeAlpha);
	}
}

void ATerPlayerController::UnregisterRebootWidget(UTerRebootWidget* Widget)
{
	if (RebootWidget.Get() == Widget) RebootWidget.Reset();
}

void ATerPlayerController::RefreshDeathPresentation()
{
	if (!IsLocalController() || IsActorBeingDestroyed()) return;
	UTerPlayerAbilitySystemComponent* ASC = GetTerAbilitySystemComponent();
	if (DeathPresentationASC != ASC)
	{
		RemoveDeathScreen();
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
	if (UTerDeathScreenWidget* Widget = DeathScreen.Get())
	{
		if (Widget->IsActivated()) return;
		const float Delay = FMath::IsFinite(Widget->ActivationDelay)
			? FMath::Max(0.0f, Widget->ActivationDelay) : 0.0f;
		// 반복 갱신은 기존 대기를 유지한다. 만료 후 사망/아바타/입력 상태를 다시 확인한다.
		if (!bDeathScreenDelayComplete && Delay > 0.0f)
		{
			if (!DeathScreenDelayTicker.IsValid())
			{
				DeathScreenDelayTicker = FTSTicker::GetCoreTicker().AddTicker(
					FTickerDelegate::CreateUObject(this, &ThisClass::HandleDeathScreenDelay), Delay);
			}
			return;
		}
		Widget->ActivateWidget();
	}
}

bool ATerPlayerController::HandleDeathScreenDelay(float)
{
	DeathScreenDelayTicker.Reset();
	bDeathScreenDelayComplete = true;
	RefreshDeathPresentation();
	return false;
}

void ATerPlayerController::HandleDeathTagChanged(FGameplayTag, int32)
{
	RefreshDeathPresentation();
}

void ATerPlayerController::RemoveDeathScreen()
{
	FTSTicker::GetCoreTicker().RemoveTicker(DeathScreenDelayTicker);
	DeathScreenDelayTicker.Reset();
	bDeathScreenDelayComplete = false;
	if (UTerDeathScreenWidget* Widget = DeathScreen.Get())
	{
		Widget->BeginExit();
		Widget->DeactivateWidget();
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
