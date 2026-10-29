#include "Player/TerPlayerController.h"

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "LoadingScreenManager.h"
#include "UnrealClient.h"
#include "Widgets/SViewport.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameModes/TerGameMode.h"
#include "Player/TerRespawnTags.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/Death/TerDeathScreenWidget.h"
#include "Slate/SRetainerWidget.h"
#include "Widgets/Layout/SBox.h"

namespace TerPlayerController_RespawnPrivate
{
	class FTransitionInputProcessor : public IInputProcessor
	{
	public:
		explicit FTransitionInputProcessor(ATerPlayerController* InController) : Controller(InController)
		{
		}

		virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override
		{
		}

		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override { return !(GIsEditor && Event.GetKey() == EKeys::Escape) && IsBlocked(); }
		virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& Event) override { return !(GIsEditor && Event.GetKey() == EKeys::Escape) && IsBlocked(); }

		virtual bool HandleAnalogInputEvent(FSlateApplication&, const FAnalogInputEvent&) override
		{
			return IsBlocked();
		}

		virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent& Event) override { return IsPointerBlocked(Event); }

		virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event) override
		{
			return IsPointerBlocked(Event);
		}

		virtual bool HandleMouseButtonUpEvent(FSlateApplication&, const FPointerEvent& Event) override { return IsPointerBlocked(Event); }

		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication&, const FPointerEvent& Event) override
		{
			return IsPointerBlocked(Event);
		}

		virtual bool
		HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent& Event, const FPointerEvent*) override
		{
			return IsPointerBlocked(Event);
		}

	private:
		bool IsPointerBlocked(const FPointerEvent& Event) const
		{
			if (!IsBlocked()) return false;
			const UGameViewportClient* Viewport = Controller->GetGameInstance()->GetGameViewportClient();
			const TSharedPtr<SViewport> Widget = Viewport->GetGameViewportWidget();
			return !GIsEditor || (Widget && Widget->GetCachedGeometry().IsUnderLocation(Event.GetScreenSpacePosition()));
		}
		bool IsBlocked() const
		{
			if (!Controller.IsValid() || !Controller->IsTransitionInputBlocked()) return false;
			const UGameInstance* Instance = Controller->GetGameInstance();
			const ULoadingScreenManager* Loading = Instance ? Instance->GetSubsystem<ULoadingScreenManager>() : nullptr;
			if (Loading && !Loading->GetLoadingFailure().IsEmpty()) return false;
			const UGameViewportClient* Viewport = Instance ? Instance->GetGameViewportClient() : nullptr;
			return Viewport && (!GIsEditor || (Viewport->Viewport && Viewport->Viewport->HasFocus()));
		}
		TWeakObjectPtr<ATerPlayerController> Controller;
	};
}

bool ATerPlayerController::RequestRespawn()
{
	ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr;
	return Mode && Mode->RequestPlayerRespawn(this);
}

void ATerPlayerController::Input_Respawn()
{
	if (IsLocalController() && !IsTransitionInputBlocked())
	{
		if (ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr)
		{
			Mode->RequestPlayerRespawnFromInput(this);
		}
	}
}

ETerPlayerTransitionState ATerPlayerController::GetPlayerTransitionState() const
{
	const ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr;
	return Mode ? Mode->GetPlayerTransitionState() : ETerPlayerTransitionState::Idle;
}

void ATerPlayerController::PrepareForPlayerTransition()
{
	ClosePauseMenu();
	ReleaseRuntimeLoadPause();
	// Accepted respawn/load returns control to gameplay; montage/world timers require an unpaused world.
	SetPause(false);
	FlushPressedKeys();
}

void ATerPlayerController::SetTransitionInputBlocked(bool bBlocked)
{
	bTransitionInputBlocked = bBlocked;
	UpdateTransitionInputBlocker();
	if (!bBlocked) RefreshDeathPresentation();
}

void ATerPlayerController::UpdateTransitionInputBlocker()
{
	if (ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr)
	{
		Mode->UpdateRespawnInput();
	}
	const bool bBlocked = IsTransitionInputBlocked();
	if (bBlocked != bTransitionIgnoredInput)
	{
		bTransitionIgnoredInput = bBlocked;
		SetIgnoreMoveInput(bBlocked);
		SetIgnoreLookInput(bBlocked);
		FlushPressedKeys();
		if (UTerPlayerAbilitySystemComponent* ASC = GetTerAbilitySystemComponent())
		{
			ASC->ResetActionInput();
		}
	}
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}
	if (bBlocked && !TransitionInputProcessor)
	{
		TransitionInputProcessor = MakeShared<TerPlayerController_RespawnPrivate::FTransitionInputProcessor>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(TransitionInputProcessor, 0);
	}
	else if (!bBlocked && TransitionInputProcessor)
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(TransitionInputProcessor);
		TransitionInputProcessor.Reset();
	}
}

bool ATerPlayerController::RequestScreenFade(bool bToBlack, float Duration)
{
	const ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr;
	if (bTransitionInputBlocked || (Mode && Mode->IsPlayerTransitionPending()))
	{
		return false;
	}
	return RequestScreenFadeInternal(bToBlack, Duration);
}

bool ATerPlayerController::RequestScreenFadeInternal(bool bToBlack, float Duration, bool bDeathPresentation)
{
	UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	if (!IsLocalController() || IsActorBeingDestroyed() || !Viewport || !FSlateApplication::IsInitialized()
		|| IsScreenFadeActive() || !FMath::IsFinite(Duration) || Duration < 0.0f)
	{
		return false;
	}
	if (ScreenFadeWidget)
	{
		Viewport->RemoveViewportWidgetContent(ScreenFadeWidget.ToSharedRef());
		ScreenFadeWidget.Reset();
	}
	ScreenFadeMID = nullptr;
	ScreenFadeBrush.SetResourceObject(nullptr);
	const UTerDeathScreenWidget* Style = bDeathPresentation && DeathScreenClass
		? DeathScreenClass->GetDefaultObject<UTerDeathScreenWidget>() : nullptr;
	if (Style && bToBlack)
	{
		const float Speed = FMath::IsFinite(Style->EffectSpeed) ? FMath::Clamp(Style->EffectSpeed, 0.25f, 4.0f) : 1.0f;
		Duration = FMath::Clamp(Style->TVOffDuration / Speed, 0.1f, 5.0f);
	}
	UMaterialInterface* Material = Style ? (bToBlack ? Style->TVOffMaterial.Get() : Style->RebootMaterial.Get()) : nullptr;
	if (Material && Material->GetMaterial()->MaterialDomain == MD_UI)
	{
		ScreenFadeMID = UMaterialInstanceDynamic::Create(Material, this);
		ScreenFadeMID->SetScalarParameterValue(TEXT("Progress"), ScreenFadeAlpha);
		ScreenFadeMID->SetVectorParameterValue(TEXT("FadeColor"), Style->TransitionColor);
		ScreenFadeMID->SetScalarParameterValue(TEXT("TileOrder"), Style->TileOrder);
		ScreenFadeMID->SetScalarParameterValue(TEXT("GridSize"), Style->TileGridSize);
		ScreenFadeBrush.SetResourceObject(ScreenFadeMID);
		ScreenFadeBrush.DrawAs = ESlateBrushDrawType::Image;
		ScreenFadeWidget = SNew(SImage).Image(&ScreenFadeBrush).Visibility(EVisibility::HitTestInvisible);
		if (!bToBlack)
		{
			const TSharedRef<SVerticalBox> LeftLog = SNew(SVerticalBox);
			const TSharedRef<SVerticalBox> RightLog = SNew(SVerticalBox);
			const TWeakObjectPtr<ATerPlayerController> WeakThis(this);
			const auto AddLines = [WeakThis, Style](const TSharedRef<SVerticalBox>& Box, const TArray<FText>& Lines, bool bBottomUp)
			{
				for (int32 SlotIndex = 0; SlotIndex < Lines.Num(); ++SlotIndex)
				{
					const int32 Index = bBottomUp ? Lines.Num() - SlotIndex - 1 : SlotIndex;
					const int32 Count = Lines.Num();
					const FLinearColor Tint = Style->RebootLogColor;
					Box->AddSlot().AutoHeight().Padding(0.0f, 2.0f)
					[
						SNew(STextBlock).Text(Lines[Index]).Font(Style->LogFont)
						.Justification(ETextJustify::Left)
						.ColorAndOpacity_Lambda([WeakThis, Index, Count, Tint]()
						{
							FLinearColor Color = Tint;
							const ATerPlayerController* PC = WeakThis.Get();
							const float Alpha = PC ? PC->ScreenFadeAlpha : 0.0f;
							const float Appearance = FMath::Clamp(((1.0f - Alpha) - static_cast<float>(Index) / FMath::Max(Count + 1, 1)) * 12.0f, 0.0f, 1.0f);
							Color.A *= Appearance * FMath::Clamp(Alpha * 5.0f, 0.0f, 1.0f);
							return FSlateColor(Color);
						})
					];
				}
			};
			AddLines(LeftLog, Style->RebootLeftLines, false);
			AddLines(RightLog, Style->RebootRightLines, true);
			const auto RetainLog = [this, Style](const TSharedRef<SVerticalBox>& Log) -> TSharedRef<SWidget>
			{
				if (!Style->TerminalEffectMaterial) return Log;
				TSharedRef<SRetainerWidget> Retainer = SNew(SRetainerWidget).RenderOnPhase(true).Phase(0).PhaseCount(1)
					[SNew(SBox).Padding(20.0f)[Log]];
				Retainer->SetWorld(GetWorld());
				Retainer->SetTextureParameter(TEXT("TerminalTexture"));
				Retainer->SetEffectMaterial(Style->TerminalEffectMaterial);
				return Retainer;
			};
			ScreenFadeWidget = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
				+ SOverlay::Slot()[ScreenFadeWidget.ToSharedRef()]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(76.0f, 76.0f, 0.0f, 0.0f)[RetainLog(LeftLog)]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.0f, 0.0f, 76.0f, 76.0f)[RetainLog(RightLog)];
			Duration = FMath::IsFinite(Style->RebootDuration) ? FMath::Clamp(Style->RebootDuration, 0.1f, 5.0f) : 2.0f;
		}
	}
	else
	{
		ScreenFadeWidget = SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor_Lambda([WeakThis = TWeakObjectPtr<ATerPlayerController>(this)]()
			{
				return FLinearColor(0.0f, 0.0f, 0.0f, WeakThis.IsValid() ? WeakThis->ScreenFadeAlpha : 0.0f);
			})
			.Visibility(EVisibility::HitTestInvisible);
	}
	// Same cover contract for death and load; the opaque hold survives pawn/widget replacement.
	Viewport->AddViewportWidgetContent(ScreenFadeWidget.ToSharedRef(), 20000);
	ScreenFadeFrom = ScreenFadeAlpha;
	ScreenFadeTo = bToBlack ? 1.0f : 0.0f;
	ScreenFadeDuration = Duration;
	ScreenFadeStartedAt = FPlatformTime::Seconds();
	ScreenFadeTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickScreenFade));
	UpdateTransitionInputBlocker();
	return true;
}

bool ATerPlayerController::TickScreenFade(float DeltaTime)
{
	if (!GetWorld() || !GetWorld()->GetGameViewport() || GetWorld()->bIsTearingDown || IsActorBeingDestroyed())
	{
		CancelScreenFadeInternal();
		return false;
	}
	const float Progress = ScreenFadeDuration > 0.0f
		                       ? FMath::Clamp(
			                       static_cast<float>((FPlatformTime::Seconds() - ScreenFadeStartedAt) /
				                       ScreenFadeDuration), 0.0f, 1.0f)
		                       : 1.0f;
	ScreenFadeAlpha = FMath::Lerp(ScreenFadeFrom, ScreenFadeTo, Progress);
	if (ScreenFadeMID) ScreenFadeMID->SetScalarParameterValue(TEXT("Progress"), ScreenFadeAlpha);
	if (Progress < 1.0f)
	{
		return true;
	}
	ScreenFadeTicker.Reset();
	if (ScreenFadeAlpha == 0.0f && ScreenFadeWidget)
	{
		GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(ScreenFadeWidget.ToSharedRef());
		ScreenFadeWidget.Reset();
		ScreenFadeMID = nullptr;
		ScreenFadeBrush.SetResourceObject(nullptr);
	}
	UpdateTransitionInputBlocker();
	BroadcastScreenFade(false);
	return false;
}

void ATerPlayerController::CancelScreenFade()
{
	const ATerGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ATerGameMode>() : nullptr;
	if (bTransitionInputBlocked || (Mode && Mode->IsPlayerTransitionPending()))
	{
		return;
	}
	CancelScreenFadeInternal();
}

void ATerPlayerController::CancelScreenFadeInternal()
{
	const bool bHadFade = IsScreenFadeActive() || ScreenFadeWidget.IsValid();
	FTSTicker::GetCoreTicker().RemoveTicker(ScreenFadeTicker);
	ScreenFadeTicker.Reset();
	if (ScreenFadeWidget)
	{
		if (UGameViewportClient* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
		{
			Viewport->RemoveViewportWidgetContent(ScreenFadeWidget.ToSharedRef());
		}
		ScreenFadeWidget.Reset();
	}
	ScreenFadeAlpha = 0.0f;
	ScreenFadeMID = nullptr;
	ScreenFadeBrush.SetResourceObject(nullptr);
	UpdateTransitionInputBlocker();
	if (bHadFade)
	{
		BroadcastScreenFade(true);
	}
}

void ATerPlayerController::BroadcastScreenFade(bool bCancelled)
{
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerScreenFadeMessage Message;
		Message.PlayerController = this;
		Message.bCovered = IsScreenCovered();
		Message.bCancelled = bCancelled;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerRespawnTags::Message_ScreenFade_Completed, Message);
	}
}
