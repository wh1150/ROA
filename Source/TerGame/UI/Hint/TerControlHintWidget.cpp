#include "UI/Hint/TerControlHintWidget.h"

#include "CommonRichTextBlock.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerControlHintMessage.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerControlHintWidget)

UTerControlHintWidget::UTerControlHintWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Fades and the shown time run on Slate real time; NativeTick stops them while the world is paused.
	bUseWorldTime = false;
}

void UTerControlHintWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Even if the WBP default turned it on, slow motion must not stretch the hint.
	bUseWorldTime = false;
	if (IsDesignTime())
	{
		// Keep the authored sample text visible in the designer.
		return;
	}
	ResetToHidden();

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		HintListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerPlayerTags::UI_ControlHint, this, &ThisClass::HandleHintMessage);
	}
}

void UTerControlHintWidget::NativeDestruct()
{
	HintListener.Unregister();
	ResetToHidden();

	Super::NativeDestruct();
}

void UTerControlHintWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	// Real time before the base class converts it, held while a pause menu or popup pauses the world.
	const UWorld* World = GetWorld();
	AdvanceHint(World && World->IsPaused() ? 0.0f : InDeltaTime);

	Super::NativeTick(MyGeometry, InDeltaTime);
}

void UTerControlHintWidget::HandleHintMessage(FGameplayTag Channel, const FTerControlHintMessage& Message)
{
	const APlayerController* OwningPlayer = GetOwningPlayer();
	if (!OwningPlayer || Message.PlayerController != OwningPlayer)
	{
		return;
	}

	const bool bShowing = Phase == EPhase::FadingIn || Phase == EPhase::Shown;
	if (Message.HintId.IsNone())
	{
		bHasPending = false;
		if (bShowing)
		{
			Phase = EPhase::FadingOut;
		}
		AdvanceHint(0.0f);
		return;
	}

	const FTerControlHintRow* Row = FindRow(Message.HintId);
	if (!Row)
	{
		UE_LOG(LogTer, Warning, TEXT("Control hint '%s' is not in the content table; ignored."), *Message.HintId.ToString());
		return;
	}

	const float Duration = ResolveDuration(*Row, Message.Duration);
	if (bShowing && Message.HintId == ShownHintId)
	{
		// The same hint again only restarts its time.
		Remaining = Duration;
		bHasPending = false;
		return;
	}

	if (Phase == EPhase::Hidden)
	{
		ShowNow(Message.HintId, *Row, Duration);
	}
	else
	{
		// Fade the current hint out first (from its current opacity); the latest request wins.
		bHasPending = true;
		PendingHintId = Message.HintId;
		PendingDuration = Duration;
		Phase = EPhase::FadingOut;
	}
	AdvanceHint(0.0f);
}

const FTerControlHintRow* UTerControlHintWidget::FindRow(const FName HintId) const
{
	const UScriptStruct* RowStruct = ContentTable ? ContentTable->GetRowStruct() : nullptr;
	if (HintId.IsNone() || !RowStruct || !RowStruct->IsChildOf(FTerControlHintRow::StaticStruct()))
	{
		return nullptr;
	}
	return ContentTable->FindRow<FTerControlHintRow>(HintId, TEXT("TerControlHint"), false);
}

float UTerControlHintWidget::ResolveDuration(const FTerControlHintRow& Row, const float MessageDuration) const
{
	if (FMath::IsFinite(MessageDuration) && MessageDuration > 0.0f)
	{
		return MessageDuration;
	}
	return FMath::Max(Row.Duration, 0.0f);
}

void UTerControlHintWidget::ShowNow(const FName HintId, const FTerControlHintRow& Row, const float Duration)
{
	bHasPending = false;
	ShownHintId = HintId;
	Remaining = Duration;
	Phase = EPhase::FadingIn;
	Opacity = 0.0f;
	if (HintText)
	{
		HintText->SetText(Row.Text);
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	ApplyOpacity();
}

void UTerControlHintWidget::ResetToHidden()
{
	Phase = EPhase::Hidden;
	Opacity = 0.0f;
	Remaining = 0.0f;
	ShownHintId = NAME_None;
	bHasPending = false;
	PendingHintId = NAME_None;
	PendingDuration = 0.0f;
	if (HintText)
	{
		// Also releases the inline key widgets of the old text.
		HintText->SetText(FText::GetEmpty());
	}
	// Collapsed widgets are not ticked.
	SetVisibility(ESlateVisibility::Collapsed);
	ApplyOpacity();
}

void UTerControlHintWidget::AdvanceHint(const float DeltaSeconds)
{
	switch (Phase)
	{
	case EPhase::FadingIn:
		Opacity = FadeInTime > UE_KINDA_SMALL_NUMBER ? FMath::Min(1.0f, Opacity + DeltaSeconds / FadeInTime) : 1.0f;
		if (Opacity >= 1.0f)
		{
			Phase = EPhase::Shown;
		}
		break;

	case EPhase::Shown:
		Remaining -= DeltaSeconds;
		if (Remaining <= 0.0f)
		{
			Remaining = 0.0f;
			Phase = EPhase::FadingOut;
		}
		break;

	case EPhase::FadingOut:
		Opacity = FadeOutTime > UE_KINDA_SMALL_NUMBER ? FMath::Max(0.0f, Opacity - DeltaSeconds / FadeOutTime) : 0.0f;
		if (Opacity <= 0.0f)
		{
			const FTerControlHintRow* Row = bHasPending ? FindRow(PendingHintId) : nullptr;
			if (Row)
			{
				ShowNow(PendingHintId, *Row, PendingDuration);
			}
			else
			{
				ResetToHidden();
			}
			return;
		}
		break;

	case EPhase::Hidden:
	default:
		return;
	}
	ApplyOpacity();
}

void UTerControlHintWidget::ApplyOpacity()
{
	if (HintBox)
	{
		HintBox->SetRenderOpacity(Opacity);
	}
}
