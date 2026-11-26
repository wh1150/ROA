#include "UI/Popup/TerPopupDialogWidget.h"

#include "CommonRichTextBlock.h"
#include "CommonTextBlock.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Engine/Texture2D.h"
#include "Input/NavigationReply.h"
#include "Materials/MaterialInterface.h"
#include "TerLogChannels.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"

#include "Player/Input/TerUIInput.h"
#include "Player/TerPlayerTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPopupDialogWidget)

#define LOCTEXT_NAMESPACE "Ter.PopupDialog"

namespace TerPopupDialogWidgetPrivate
{
	const FVector2D DefaultMaterialImageSize(512.0, 288.0);
	constexpr float AnalogDeadZone = 0.2f;
}

UTerPopupDialogWidget::UTerPopupDialogWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InputConfig = ETerUIWidgetInputMode::Menu;
	SetIsFocusable(true);
}

void UTerPopupDialogWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ConfirmButton)
	{
		ConfirmButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleConfirmClicked);
	}

	if (ConfirmHint)
	{
		ConfirmHint->SetHint(ETerUIKeyHint::Confirm);
	}

	if (BackHint)
	{
		BackHint->SetHint(ETerUIKeyHint::Back);
		BackHint->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleBackHintClicked);
	}
}

void UTerPopupDialogWidget::ShowPopup(FName PopupId)
{
	FTerUIDialogDescriptor Descriptor;
	Descriptor.ConfirmText = LOCTEXT("Confirm", "확인");
	Descriptor.CancelText = LOCTEXT("Close", "닫기");

	const FTerPopupContentRow* Row = nullptr;
	if (ContentTable)
	{
		Row = ContentTable->FindRow<FTerPopupContentRow>(PopupId, TEXT("TerPopupDialog"), false);
	}

	Pages.Reset();
	if (Row)
	{
		Descriptor.Header = Row->Title;
		Pages = Row->Pages;
	}
	else
	{
		// 문구가 없어도 팝업은 띄우고 닫을 수 있어야 한다. 그렇지 않으면 이벤트가 일시정지 상태로 남는다.
		UE_LOG(LogTer, Warning, TEXT("Popup '%s': no row in content table '%s'."),
			*PopupId.ToString(),
			*GetNameSafe(ContentTable));
		Descriptor.Header = FText::FromName(PopupId);
	}

	// 페이지가 없는 행도 빈 페이지 하나로 표시해 닫을 수 있게 한다.
	if (Pages.IsEmpty())
	{
		Pages.AddDefaulted();
	}

	PageIndex = 0;
	Descriptor.Body = Pages[0].Body;

	bDismissed = false;
	SetupDialog(Descriptor);
	ApplyPage();
}

void UTerPopupDialogWidget::SetupDialog(const FTerUIDialogDescriptor& Descriptor)
{
	Super::SetupDialog(Descriptor);

	if (HeaderText)
	{
		HeaderText->SetText(Descriptor.Header);
	}

	if (BodyText)
	{
		BodyText->SetText(Descriptor.Body);
	}

	if (ConfirmHint)
	{
		ConfirmHint->SetLabel(Descriptor.ConfirmText);
	}

	if (BackHint)
	{
		BackHint->SetLabel(Descriptor.CancelText);
	}
}

void UTerPopupDialogWidget::ShowNextPage()
{
	if (PageIndex + 1 >= Pages.Num())
	{
		return;
	}

	++PageIndex;
	ApplyPage();
}

void UTerPopupDialogWidget::ShowPreviousPage()
{
	if (PageIndex <= 0)
	{
		return;
	}

	--PageIndex;
	ApplyPage();
}

int32 UTerPopupDialogWidget::GetPageIndex() const
{
	return PageIndex;
}

int32 UTerPopupDialogWidget::GetPageCount() const
{
	return Pages.Num();
}

bool UTerPopupDialogWidget::IsLastPage() const
{
	return PageIndex >= Pages.Num() - 1;
}

void UTerPopupDialogWidget::ApplyPage()
{
	if (!Pages.IsValidIndex(PageIndex))
	{
		return;
	}

	const FTerPopupPage& Page = Pages[PageIndex];
	if (BodyText)
	{
		BodyText->SetText(Page.Body);
	}

	if (BodyScroll)
	{
		BodyScroll->ScrollToStart();
	}

	ApplyPageImage(Page);

	const bool bLastPage = IsLastPage();
	if (PageText)
	{
		PageText->SetText(FText::Format(
			LOCTEXT("PageIndicator", "{0} / {1}"),
			FText::AsNumber(PageIndex + 1),
			FText::AsNumber(Pages.Num())));
		PageText->SetVisibility(Pages.Num() > 1 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	// 마지막 페이지 전에는 닫기 입력이 의미 없으므로 확인 버튼을 비활성으로 보이고 닫기 안내를 숨긴다.
	if (ConfirmButton)
	{
		ConfirmButton->SetIsEnabled(bLastPage);
	}

	if (BackHint)
	{
		BackHint->SetVisibility(bLastPage ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	OnPageChanged(PageIndex, Pages.Num());

	// --- 페이지를 바꾼 뒤에도 팝업 본체가 입력을 받는다.
	if (GetCachedWidget().IsValid())
	{
		SetFocus();
	}
}

void UTerPopupDialogWidget::ApplyPageImage(const FTerPopupPage& Page)
{
	if (!PageImage)
	{
		return;
	}

	UWidget* ImageArea = PageImageBox ? PageImageBox.Get() : static_cast<UWidget*>(PageImage.Get());
	const bool bHasTexture = !Page.ImageTexture.IsNull();
	const bool bHasMaterial = !Page.ImageMaterial.IsNull();
	if (!bHasTexture && !bHasMaterial)
	{
		// 이전 페이지의 비동기 로드를 취소하고 그림을 비운다.
		PageImage->SetBrushFromTexture(nullptr);
		ImageArea->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// 크기는 브러시 ImageSize로만 정한다. 리소스를 먼저 비워 이전 페이지 그림과 크기가 남지 않게 하고,
	// 텍스처 원본 크기(bMatchSize)는 리소스가 바뀔 때만 적용되므로 같은 텍스처로 돌아와도 다시 맞춰진다.
	const bool bMatchTextureSize = bHasTexture && Page.ImageSize.IsNearlyZero();
	FSlateBrush Brush = PageImage->GetBrush();
	Brush.SetResourceObject(nullptr);
	if (bHasTexture)
	{
		Brush.ImageSize = Page.ImageSize;
	}
	else
	{
		Brush.ImageSize = Page.ImageSize.IsNearlyZero()
			? TerPopupDialogWidgetPrivate::DefaultMaterialImageSize
			: Page.ImageSize;
	}
	PageImage->SetBrush(Brush);

	// UImage는 새 요청 때 이전 비동기 로드를 취소하고, 늦게 끝난 이전 요청은 경로 비교로 무시한다.
	if (bHasTexture)
	{
		PageImage->SetBrushFromSoftTexture(Page.ImageTexture, bMatchTextureSize);
	}
	else
	{
		PageImage->SetBrushFromSoftMaterial(Page.ImageMaterial);
	}

	ImageArea->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UTerPopupDialogWidget::ScrollBody(float Delta)
{
	if (!BodyScroll)
	{
		return;
	}

	const float NewOffset = FMath::Clamp(BodyScroll->GetScrollOffset() + Delta, 0.f, BodyScroll->GetScrollOffsetOfEnd());
	BodyScroll->SetScrollOffset(NewOffset);
}

void UTerPopupDialogWidget::RequestDismiss(ETerUIDialogResult Result)
{
	if (bDismissed)
	{
		return;
	}

	bDismissed = true;
	// Deactivate before notifying: listeners can push the next popup synchronously, and the layer stack
	// only removes a covered popup that is already deactivated (otherwise it reappears when the next one closes).
	CloseDialog(Result);
	OnPopupDismissed.Broadcast(this);
}

void UTerPopupDialogWidget::TryDismissFromInput(ETerUIDialogResult Result)
{
	if (!IsLastPage())
	{
		return;
	}

	RequestDismiss(Result);
}

void UTerPopupDialogWidget::CloseWithoutDismiss()
{
	bDismissed = true;
	DeactivateWidget();
}

void UTerPopupDialogWidget::NativeDestruct()
{
	if (BackHint)
	{
		BackHint->OnClicked.RemoveDynamic(this, &ThisClass::HandleBackHintClicked);
	}

	// 확인·뒤로가 아닌 경로(레이어 정리, 다른 코드의 제거)로 빠져도 요청 쪽이 일시정지를 풀 수 있게 알린다.
	// 스택에서 덮인 위젯은 해체되지 않으므로 여기로 오지 않는다.
	if (!bDismissed)
	{
		UE_LOG(LogTer, Warning, TEXT("Popup '%s' was removed without user input; reporting it as closed."),
			*GetName());
		bDismissed = true;
		OnPopupDismissed.Broadcast(this);
	}

	Super::NativeDestruct();
}

UWidget* UTerPopupDialogWidget::NativeGetDesiredFocusTarget() const
{
	return const_cast<UTerPopupDialogWidget*>(this);
}

FReply UTerPopupDialogWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	// 방향·확인·닫기 키는 UI IMC의 매핑으로 판정한다.
	const EUINavigation Direction = TerUIInput::GetDirection(*this, Key);
	if (Direction == EUINavigation::Left)
	{
		ShowPreviousPage();
		return FReply::Handled();
	}

	if (Direction == EUINavigation::Right)
	{
		ShowNextPage();
		return FReply::Handled();
	}

	if (Direction == EUINavigation::Up)
	{
		ScrollBody(-KeyScrollStep);
		return FReply::Handled();
	}

	if (Direction == EUINavigation::Down)
	{
		ScrollBody(KeyScrollStep);
		return FReply::Handled();
	}

	// 마지막 페이지 전에는 닫기 키를 소비만 하고 무시한다. 일시정지 메뉴 등으로 새지 않게 한다.
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Back, Key))
	{
		TryDismissFromInput(ETerUIDialogResult::Cancelled);
		return FReply::Handled();
	}

	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Confirm, Key))
	{
		TryDismissFromInput(ETerUIDialogResult::Confirmed);
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(Geometry, Event);
}

FNavigationReply UTerPopupDialogWidget::NativeOnNavigation(const FGeometry&, const FNavigationEvent& Event,
	const FNavigationReply&)
{
	const EUINavigation Direction = Event.GetNavigationType();
	if (Direction == EUINavigation::Left)
	{
		ShowPreviousPage();
	}
	else if (Direction == EUINavigation::Right)
	{
		ShowNextPage();
	}

	// --- 왼쪽 스틱을 비롯한 Slate 내비게이션에서도 버튼으로 포커스가 이동하지 않는다.
	return FNavigationReply::Explicit(GetCachedWidget());
}

FReply UTerPopupDialogWidget::NativeOnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event)
{
	const float Value = Event.GetAnalogValue();
	if (TerUIInput::IsActionKey(*this, TerPlayerTags::Input_UI_Scroll, Event.GetKey()) && FMath::Abs(Value) > TerPopupDialogWidgetPrivate::AnalogDeadZone)
	{
		// 스틱을 위로 밀면(양수) 위로 스크롤한다.
		ScrollBody(-Value * AnalogScrollSpeed);
		return FReply::Handled();
	}

	return Super::NativeOnAnalogValueChanged(Geometry, Event);
}

bool UTerPopupDialogWidget::NativeOnHandleBackAction()
{
	TryDismissFromInput(ETerUIDialogResult::Cancelled);
	return true;
}

void UTerPopupDialogWidget::HandleConfirmClicked()
{
	TryDismissFromInput(ETerUIDialogResult::Confirmed);
}

void UTerPopupDialogWidget::HandleBackHintClicked()
{
	TryDismissFromInput(ETerUIDialogResult::Cancelled);
}

#undef LOCTEXT_NAMESPACE
