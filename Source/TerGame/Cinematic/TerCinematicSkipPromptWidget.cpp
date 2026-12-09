#include "Cinematic/TerCinematicSkipPromptWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Image.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/TerCinematicTypes.h"
#include "Player/TerPlayerTags.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCinematicSkipPromptWidget)

bool UTerCinematicSkipPromptWidget::IsPromptShown() const
{
	return bPromptShown;
}

float UTerCinematicSkipPromptWidget::GetHoldProgress() const
{
	return HoldProgress;
}

void UTerCinematicSkipPromptWidget::NativeConstruct()
{
	Super::NativeConstruct();

	bPromptShown = false;
	HoldProgress = 0.0f;
	SetVisibility(ESlateVisibility::Collapsed);
	ApplyGauge();

	if (!UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}

	UGameplayMessageSubsystem& Messages = UGameplayMessageSubsystem::Get(this);
	SkipStateListener = Messages.RegisterListener<FTerCinematicSkipState>(
		TerPlayerTags::Message_CinematicSkip_Changed,
		this,
		&ThisClass::HandleSkipState);

	// 시네마틱 도중에 생성됐을 수 있으므로 현재 상태를 한 번 요청한다.
	FTerCinematicSkipStateRequest Request;
	Request.Player = GetOwningPlayer();
	if (Request.Player)
	{
		Messages.BroadcastMessage(TerPlayerTags::Message_CinematicSkip_Request, Request);
	}
}

void UTerCinematicSkipPromptWidget::NativeDestruct()
{
	SkipStateListener.Unregister();
	bPromptShown = false;
	HoldProgress = 0.0f;

	Super::NativeDestruct();
}

void UTerCinematicSkipPromptWidget::HandleSkipState(FGameplayTag Channel, const FTerCinematicSkipState& State)
{
	const APlayerController* OwningPlayer = GetOwningPlayer();
	if (!OwningPlayer || State.Player != OwningPlayer)
	{
		return;
	}

	// bShowPrompt는 컨트롤러가 스킵 가능할 때만 켠다(로딩 미완료·페이드·일시정지 중에는 꺼짐).
	const bool bShown = State.bActive && State.bShowPrompt;
	float Progress = 0.0f;
	if (bShown)
	{
		Progress = FMath::Clamp(State.HoldProgress, 0.0f, 1.0f);
	}

	SetPromptShown(bShown);
	SetHoldProgress(Progress);
}

void UTerCinematicSkipPromptWidget::SetPromptShown(bool bShown)
{
	if (bPromptShown == bShown)
	{
		return;
	}

	bPromptShown = bShown;
	if (bShown)
	{
		SetVisibility(ESlateVisibility::HitTestInvisible);
		if (ShowAnimation)
		{
			PlayAnimationForward(ShowAnimation);
		}
	}
	else
	{
		// 스킵 수락·시네마틱 종료 때는 화면 전환이 따로 있으므로 바로 접는다.
		if (ShowAnimation)
		{
			StopAnimation(ShowAnimation);
		}
		SetVisibility(ESlateVisibility::Collapsed);
	}

	OnPromptShownChanged(bShown);
}

void UTerCinematicSkipPromptWidget::SetHoldProgress(float Progress)
{
	if (FMath::IsNearlyEqual(HoldProgress, Progress))
	{
		return;
	}

	HoldProgress = Progress;
	ApplyGauge();
	OnHoldProgressChanged(Progress);
}

void UTerCinematicSkipPromptWidget::ApplyGauge()
{
	if (!HoldGauge)
	{
		return;
	}

	// 호 길이가 0이어도 링 시작점에 점이 남으므로 진행도가 없으면 게이지를 숨긴다.
	if (HoldProgress > 0.0f)
	{
		HoldGauge->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		HoldGauge->SetVisibility(ESlateVisibility::Hidden);
	}

	if (GaugeParameterName.IsNone())
	{
		return;
	}

	// 브러시가 머티리얼이 아니면 동적 머티리얼이 없다.
	UMaterialInstanceDynamic* Material = HoldGauge->GetDynamicMaterial();
	if (!Material)
	{
		return;
	}

	Material->SetScalarParameterValue(GaugeParameterName, HoldProgress * GaugeParameterScale);
}
