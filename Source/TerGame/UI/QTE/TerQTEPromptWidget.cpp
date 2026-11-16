#include "UI/QTE/TerQTEPromptWidget.h"

#include "CommonTextBlock.h"
#include "Components/Image.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "QTE/TerQTETags.h"
#include "QTE/TerQTETypes.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerQTEPromptWidget)

namespace TerQTEPromptWidgetPrivate
{
	// 취소 동작 전체 길이 중 붉게 물드는 구간의 비율. 나머지 구간에서 흔들리며 사라진다.
	constexpr float CancelTintPortion = 0.35f;

	float Progress(const float Elapsed, const float Duration)
	{
		return Duration > UE_KINDA_SMALL_NUMBER ? FMath::Clamp(Elapsed / Duration, 0.0f, 1.0f) : 1.0f;
	}
}

UTerQTEPromptWidget::UTerQTEPromptWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 감속 중에도 실시간으로 움직여야 한다.
	bUseWorldTime = false;
}

void UTerQTEPromptWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// WBP 기본값이 켜 두었더라도 월드 시간을 쓰지 않는다.
	bUseWorldTime = false;
	Phase = EPhase::Hidden;
	ActiveGateId.Invalidate();
	ShownContent = FTerQTEPromptRow();
	SetVisibility(ESlateVisibility::Collapsed);
	ApplyNeutralVisuals();

	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		PromptListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
			TerQTETags::UI_Prompt, this, &ThisClass::HandlePromptMessage);
	}
}

void UTerQTEPromptWidget::NativeDestruct()
{
	PromptListener.Unregister();
	Phase = EPhase::Hidden;
	ActiveGateId.Invalidate();

	Super::NativeDestruct();
}

void UTerQTEPromptWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	// 기반 클래스가 델타를 월드 시간으로 바꾸기 전의 Slate 실시간 델타를 쓴다.
	AdvancePrompt(InDeltaTime);

	Super::NativeTick(MyGeometry, InDeltaTime);
}

void UTerQTEPromptWidget::HandlePromptMessage(FGameplayTag Channel, const FTerQTEPromptMessage& Message)
{
	const APlayerController* OwningPlayer = GetOwningPlayer();
	if (!OwningPlayer || Message.PlayerController != OwningPlayer)
	{
		return;
	}

	if (Message.bVisible)
	{
		ShowPrompt(Message.GateId, Message.PromptId);
		return;
	}

	// 이미 사라지는 중이거나 다른 게이트의 숨김이면 무시한다.
	if (Phase != EPhase::Shown || Message.GateId != ActiveGateId)
	{
		return;
	}

	BeginHide(Message.EndReason == ETerQTEPromptEndReason::Input ? EPhase::Success : EPhase::Cancel);
}

void UTerQTEPromptWidget::ShowPrompt(const FGuid& GateId, const FName PromptId)
{
	ActiveGateId = GateId;
	ShownContent = ResolveContent(PromptId);

	if (KeyHint)
	{
		// 액션이 없으면 KeyHint가 고정 UI 키 아이콘으로 돌아가므로 통째로 접는다.
		KeyHint->SetInputAction(ShownContent.InputAction);
		KeyHint->SetVisibility(ShownContent.InputAction ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (PromptLabel)
	{
		PromptLabel->SetText(ShownContent.Label);
	}

	// 사라지는 중이었더라도 새 게이트로 처음부터 다시 띄운다.
	Phase = EPhase::Shown;
	PhaseElapsed = 0.0f;
	PulseElapsed = 0.0f;
	SetVisibility(ESlateVisibility::HitTestInvisible);
	ApplyPhaseVisuals();
}

void UTerQTEPromptWidget::BeginHide(const EPhase HidePhase)
{
	Phase = HidePhase;
	PhaseElapsed = 0.0f;

	const float Duration = HidePhase == EPhase::Success ? SuccessDuration : CancelDuration;
	if (Duration <= UE_KINDA_SMALL_NUMBER)
	{
		FinishHide();
		return;
	}

	ApplyPhaseVisuals();
}

void UTerQTEPromptWidget::FinishHide()
{
	Phase = EPhase::Hidden;
	ActiveGateId.Invalidate();
	ShownContent = FTerQTEPromptRow();
	SetVisibility(ESlateVisibility::Collapsed);
	ApplyNeutralVisuals();
}

FTerQTEPromptRow UTerQTEPromptWidget::ResolveContent(const FName PromptId) const
{
	FTerQTEPromptRow Content;

	const UScriptStruct* RowStruct = ContentTable ? ContentTable->GetRowStruct() : nullptr;
	if (!PromptId.IsNone() && RowStruct && RowStruct->IsChildOf(FTerQTEPromptRow::StaticStruct()))
	{
		if (const FTerQTEPromptRow* Row = ContentTable->FindRow<FTerQTEPromptRow>(PromptId, TEXT("TerQTEPrompt"), false))
		{
			Content = *Row;
		}
	}

	if (Content.Label.IsEmpty())
	{
		Content.Label = DefaultLabel;
	}

	return Content;
}

void UTerQTEPromptWidget::AdvancePrompt(const float DeltaSeconds)
{
	if (Phase == EPhase::Hidden)
	{
		return;
	}

	const float Delta = FMath::Max(0.0f, DeltaSeconds);
	PhaseElapsed += Delta;

	if (Phase == EPhase::Shown)
	{
		PulseElapsed += Delta;
	}
	else if (PhaseElapsed >= (Phase == EPhase::Success ? SuccessDuration : CancelDuration))
	{
		FinishHide();
		return;
	}

	ApplyPhaseVisuals();
}

void UTerQTEPromptWidget::ApplyPhaseVisuals()
{
	using namespace TerQTEPromptWidgetPrivate;

	float Scale = 1.0f;
	float Opacity = 1.0f;
	float OffsetX = 0.0f;
	FLinearColor Tint = FLinearColor::White;
	float RingScale = 1.0f;
	float RingOpacity = 0.0f;
	float FlashOpacity = 0.0f;

	switch (Phase)
	{
	case EPhase::Shown:
	{
		const float Eased = FMath::InterpEaseOut(0.0f, 1.0f, Progress(PhaseElapsed, ShowDuration), 2.0f);
		Scale = FMath::Lerp(ShowStartScale, 1.0f, Eased);
		Opacity = Eased;

		const float Cycle = PulsePeriod > UE_KINDA_SMALL_NUMBER ? FMath::Fmod(PulseElapsed, PulsePeriod) / PulsePeriod : 0.0f;
		RingScale = FMath::Lerp(1.0f, PulseMaxScale, Cycle);
		RingOpacity = PulseOpacity * (1.0f - Cycle);
		break;
	}
	case EPhase::Success:
	{
		const float Alpha = Progress(PhaseElapsed, SuccessDuration);
		Scale = FMath::Lerp(1.0f, SuccessEndScale, Alpha);
		Opacity = 1.0f - Alpha;
		FlashOpacity = FMath::Square(1.0f - Alpha);
		break;
	}
	case EPhase::Cancel:
	{
		const float Alpha = Progress(PhaseElapsed, CancelDuration);
		Tint = FMath::Lerp(FLinearColor::White, CancelTint, FMath::Clamp(Alpha / CancelTintPortion, 0.0f, 1.0f));

		// 물든 뒤부터 흔들리고, 흔들림은 사라지면서 잦아든다.
		const float ShakeAlpha = FMath::Clamp((Alpha - CancelTintPortion) / (1.0f - CancelTintPortion), 0.0f, 1.0f);
		const float ShakeTime = FMath::Max(0.0f, PhaseElapsed - CancelDuration * CancelTintPortion);
		OffsetX = CancelShakeDistance * FMath::Sin(CancelShakeFrequency * ShakeTime) * (1.0f - ShakeAlpha);
		Opacity = 1.0f - ShakeAlpha;
		break;
	}
	default:
		break;
	}

	SetRenderScale(FVector2D(Scale, Scale));
	SetRenderOpacity(Opacity);
	// 행의 표시 위치가 기준이고, 취소 흔들림은 그 위에 더한다.
	SetRenderTranslation(ShownContent.ScreenOffset + FVector2D(OffsetX, 0.0f));
	SetColorAndOpacity(Tint);

	if (PulseRing)
	{
		PulseRing->SetRenderScale(FVector2D(RingScale, RingScale));
		PulseRing->SetRenderOpacity(RingOpacity);
	}

	if (FlashImage)
	{
		FlashImage->SetRenderOpacity(FlashOpacity);
	}
}

void UTerQTEPromptWidget::ApplyNeutralVisuals()
{
	SetRenderScale(FVector2D(1.0f, 1.0f));
	SetRenderOpacity(1.0f);
	SetRenderTranslation(FVector2D::ZeroVector);
	SetColorAndOpacity(FLinearColor::White);

	if (PulseRing)
	{
		PulseRing->SetRenderScale(FVector2D(1.0f, 1.0f));
		PulseRing->SetRenderOpacity(0.0f);
	}

	if (FlashImage)
	{
		FlashImage->SetRenderOpacity(0.0f);
	}
}

bool UTerQTEPromptWidget::IsPromptVisible() const
{
	return Phase != EPhase::Hidden;
}

bool UTerQTEPromptWidget::IsHiding() const
{
	return Phase == EPhase::Success || Phase == EPhase::Cancel;
}

FGuid UTerQTEPromptWidget::GetActiveGateId() const
{
	return ActiveGateId;
}

FText UTerQTEPromptWidget::GetShownLabel() const
{
	return ShownContent.Label;
}

UInputAction* UTerQTEPromptWidget::GetShownInputAction() const
{
	return ShownContent.InputAction;
}

FVector2D UTerQTEPromptWidget::GetShownScreenOffset() const
{
	return ShownContent.ScreenOffset;
}
