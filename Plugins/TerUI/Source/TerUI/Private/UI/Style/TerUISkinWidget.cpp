#include "UI/Style/TerUISkinWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Framework/Application/SlateApplication.h"
#include "Blueprint/WidgetTree.h"
#include "Components/AudioComponent.h"
#include "CommonTextBlock.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/NamedSlot.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundClass.h"
#include "UI/Style/TerUIPalette.h"
#include "UI/Style/TerUIStyleSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerUISkinWidget)

namespace TerUISkinPrivate
{
	const FName HoverProgressParameter(TEXT("HoverProgress"));
	const FName BracketOffsetParameter(TEXT("BracketOffset"));
	const FName InvertParameter(TEXT("Invert"));
	const FName SelectedParameter(TEXT("Selected"));
	const FName WarningParameter(TEXT("Warn"));
	const FName SizeParameter(TEXT("Size"));
	/** A button skin always covers its whole button. */
	void FillButtonSlot(UWidget* Skin)
	{
		if (UButtonSlot* ButtonSlot = Skin ? Cast<UButtonSlot>(Skin->Slot) : nullptr)
		{
			ButtonSlot->SetHorizontalAlignment(HAlign_Fill);
			ButtonSlot->SetVerticalAlignment(VAlign_Fill);
			ButtonSlot->SetPadding(FMargin(0.f));
		}
	}

	const FName SlotCustomContentName(TEXT("Slot_CustomContent"));
	const FName SlotControllerName(TEXT("Slot_Controller"));
	constexpr float IdleBracketOffset = 6.f;

	/** Walks panel children without entering user widgets (nested skins style themselves). */
	void ForEachContentWidget(UWidget* Widget, const TFunctionRef<void(UWidget*)> Visit)
	{
		if (!Widget) { return; }
		Visit(Widget);
		if (const UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index) { ForEachContentWidget(Panel->GetChildAt(Index), Visit); }
		}
	}

	void SetContentPadding(UWidget* Widget, const FMargin& Padding)
	{
		if (!Widget) { return; }
		if (UOverlaySlot* Overlay = Cast<UOverlaySlot>(Widget->Slot)) { Overlay->SetPadding(Padding); }
		else if (UHorizontalBoxSlot* Horizontal = Cast<UHorizontalBoxSlot>(Widget->Slot)) { Horizontal->SetPadding(Padding); }
	}
}

using namespace TerUISkinPrivate;

// --- UTerUISkinWidget -------------------------------------------------------------------------------------------------

UTerUISkinWidget::UTerUISkinWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetVisibilityInternal(ESlateVisibility::SelfHitTestInvisible);
}

void UTerUISkinWidget::SetStyle(UTerUISkinStyle* InStyle)
{
	if (Style == InStyle) { return; }
	Style = InStyle;
	BaseMaterial = nullptr;
	ApplyStyle();
	ApplyVisuals();
}

void UTerUISkinWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	BaseMaterial = nullptr;
	ApplyStyle();
	ApplyVisuals();
}

void UTerUISkinWidget::NativeConstruct()
{
	Super::NativeConstruct();
	bHighlightRefreshPending = true;
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().OnFocusChanging().RemoveAll(this);
		FSlateApplication::Get().OnFocusChanging().AddUObject(this, &ThisClass::HandleSlateFocusChanging);
	}
	bHighlighted = false;
	HighlightAlpha = 0.f;
	BracketOffset = IdleBracketOffset;
	AppliedSize = FVector2D::ZeroVector;
	ApplyVisuals();
}

void UTerUISkinWidget::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// The SDF draws in pixels, so the material needs the drawn size (it changes with layout and DPI).
	if (Img_SDF_Base && BaseMaterial)
	{
		const FVector2D Size = Img_SDF_Base->GetCachedGeometry().GetLocalSize();
		if (!Size.Equals(AppliedSize, 0.5))
		{
			AppliedSize = Size;
			BaseMaterial->SetVectorParameterValue(SizeParameter, FLinearColor(Size.X, Size.Y, 0.f, 0.f));
		}
	}
	const bool bInputEnabled = IsHighlightInputEnabled();
	if (bInputEnabled != bLastHighlightInputEnabled)
	{
		bLastHighlightInputEnabled = bInputEnabled;
		RequestHighlightRefresh();
	}
	if (!bHighlightRefreshPending) { return; }
	bHighlightRefreshPending = false;
	const bool bNewHighlight = ComputeHighlight();
	if (bNewHighlight != bHighlighted)
	{
		bHighlighted = bNewHighlight;
		if (bHighlighted && Style) { PlayStyleSound(Style->HighlightSound); }
		UpdateHighlightState(bHighlighted);
	}
}

void UTerUISkinWidget::NativeDestruct()
{
    if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().OnFocusChanging().RemoveAll(this); }
    Super::NativeDestruct();
}

void UTerUISkinWidget::RequestHighlightRefresh()
{
    bHighlightRefreshPending = true;
}

void UTerUISkinWidget::HandleSlateFocusChanging(const FFocusEvent&, const FWeakWidgetPath&, const TSharedPtr<SWidget>&, const FWidgetPath&, const TSharedPtr<SWidget>&)
{
    RequestHighlightRefresh();
}

void UTerUISkinWidget::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
    Super::NativeOnMouseEnter(Geometry, Event);
    RequestHighlightRefresh();
}

void UTerUISkinWidget::NativeOnMouseLeave(const FPointerEvent& Event)
{
    Super::NativeOnMouseLeave(Event);
    RequestHighlightRefresh();
}

void UTerUISkinWidget::UpdateHighlightState_Implementation(const bool bIsHighlighted)
{
	if (Anim_Highlight)
	{
		if (bIsHighlighted) { PlayAnimationForward(Anim_Highlight); }
		else { PlayAnimationReverse(Anim_Highlight); }
		return;
	}
	SetBracketOffset(bIsHighlighted ? 0.f : IdleBracketOffset);
	SetHighlightAlpha(bIsHighlighted ? 1.f : 0.f);
}

void UTerUISkinWidget::SetHighlightAlpha(const float InAlpha)
{
	if (HighlightAlpha == InAlpha)
	{
		return;
	}
	HighlightAlpha = InAlpha;
	ApplyVisuals();
}

void UTerUISkinWidget::SetBracketOffset(const float InOffset)
{
	BracketOffset = InOffset;
	SetMaterialScalar(BracketOffsetParameter, BracketOffset, AppliedBracketOffset);
}

void UTerUISkinWidget::SetParentInversion(const float InInversion)
{
	if (FMath::IsNearlyEqual(ParentInversion, InInversion)) { return; }
	ParentInversion = InInversion;
	ApplyVisuals();
}

void UTerUISkinWidget::SetSelected(const bool bInSelected)
{
	if (bSelected == bInSelected) { return; }
	bSelected = bInSelected;
	ApplyVisuals();
}

void UTerUISkinWidget::SetWarning(const bool bInWarning)
{
	if (bWarning == bInWarning) { return; }
	bWarning = bInWarning;
	ApplyVisuals();
}

void UTerUISkinWidget::PrepareBoot()
{
	if (Anim_Boot) { StopAnimation(Anim_Boot); }
	SetRenderOpacity(0.f);
}

void UTerUISkinWidget::PlayBoot()
{
	if (Anim_Boot) { PlayAnimation(Anim_Boot); }
	else { SetRenderOpacity(1.f); }
}

void UTerUISkinWidget::PlayStyleSound(USoundBase* Sound) const
{
	if (!Sound) { return; }
	// CreateSound2D is the UI-sound path of PlaySound2D, but lets the project sound class apply before playing.
	if (UAudioComponent* Audio = UGameplayStatics::CreateSound2D(this, Sound, 1.f, 1.f, 0.f, nullptr, false, true))
	{
		Audio->SoundClassOverride = UTerUIStyleSettings::Get().UISoundClass.Get();
		Audio->Play();
	}
}

float UTerUISkinWidget::GetContentInversion() const
{
	const bool bInvertOnHighlight = !Style || Style->bInvertContentOnHighlight;
	return bInvertOnHighlight ? TerUIPalette::CombineInversion(HighlightAlpha, ParentInversion) : ParentInversion;
}

void UTerUISkinWidget::EnsureMaterial()
{
	if (BaseMaterial || !Img_SDF_Base) { return; }
	if (Style && Style->BaseMaterial) { Img_SDF_Base->SetBrushFromMaterial(Style->BaseMaterial); }
	BaseMaterial = Img_SDF_Base->GetDynamicMaterial();
	AppliedHighlight.Reset();
	AppliedBracketOffset.Reset();
	AppliedInversion.Reset();
	AppliedSelection.Reset();
	AppliedWarning.Reset();
	AppliedSize = FVector2D::ZeroVector;
}

void UTerUISkinWidget::ApplyStyle()
{
}

void UTerUISkinWidget::SetMaterialScalar(FName Name, float Value, TOptional<float>& AppliedValue)
{
	if (BaseMaterial && (!AppliedValue.IsSet() || AppliedValue.GetValue() != Value))
	{
		BaseMaterial->SetScalarParameterValue(Name, Value);
		AppliedValue = Value;
	}
}

void UTerUISkinWidget::SyncMaterialState()
{
	EnsureMaterial();
	SetMaterialScalar(HoverProgressParameter, HighlightAlpha, AppliedHighlight);
	SetMaterialScalar(BracketOffsetParameter, BracketOffset, AppliedBracketOffset);
	SetMaterialScalar(InvertParameter, ParentInversion, AppliedInversion);
	SetMaterialScalar(SelectedParameter, bSelected ? 1.f : 0.f, AppliedSelection);
	SetMaterialScalar(WarningParameter, bWarning ? 1.f : 0.f, AppliedWarning);
}

void UTerUISkinWidget::ApplyVisuals()
{
	SyncMaterialState();
	if (Img_FocusIndicator)
	{
		const bool bShow = !Style || Style->bShowFocusIndicator;
		Img_FocusIndicator->SetRenderOpacity(bShow ? FMath::Max(HighlightAlpha, bSelected ? 0.6f : 0.f) : 0.f);
		Img_FocusIndicator->SetColorAndOpacity(bWarning ? TerUIPalette::Warn() : TerUIPalette::Content(GetContentInversion()));
	}
}

// --- UTerUIButtonSkin -------------------------------------------------------------------------------------------------

UTerUIButtonSkin* UTerUIButtonSkin::Wrap(UButton* Button, UTerUISkinStyle* InStyle, const FText& InLabel)
{
	if (!Button) { return nullptr; }
	if (UTerUIButtonSkin* Existing = FindIn(Button))
	{
		// A skin placed in the designer keeps its own style.
		if (!Existing->Style && InStyle) { Existing->SetStyle(InStyle); }
		if (!InLabel.IsEmpty()) { Existing->SetLabelText(InLabel); }
		return Existing;
	}
	UClass* SkinClass = UTerUIStyleSettings::Get().ButtonSkinClass.Get();
	if (!SkinClass) { return nullptr; }
	UWidget* PreviousContent = Button->GetContent();
	UTerUIButtonSkin* Skin = CreateWidget<UTerUIButtonSkin>(Button, SkinClass);
	if (!Skin) { return nullptr; }
	Skin->Style = InStyle;
	Skin->LabelText = InLabel;
	Button->SetContent(Skin);
	FillButtonSlot(Skin);
	if (PreviousContent) { Skin->SetContentForSlot(SlotCustomContentName, PreviousContent); }
	TerUIPalette::ClearButtonStyle(Button);
	return Skin;
}

UTerUIButtonSkin* UTerUIButtonSkin::FindIn(const UButton* Button)
{
	return Button ? Cast<UTerUIButtonSkin>(Button->GetContent()) : nullptr;
}

void UTerUIButtonSkin::SetLabelText(const FText& InText)
{
	LabelText = InText;
	if (Txt_DefaultLabel) { Txt_DefaultLabel->SetText(LabelText); }
}

UButton* UTerUIButtonSkin::GetOwningButton() const
{
	return Cast<UButton>(GetParent());
}

void UTerUIButtonSkin::NativePreConstruct()
{
	if (Txt_DefaultLabel)
	{
		Txt_DefaultLabel->SetText(LabelText);
		const bool bHasCustomContent = Slot_CustomContent && Slot_CustomContent->GetContent();
		Txt_DefaultLabel->SetVisibility(bHasCustomContent ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	Super::NativePreConstruct();
}

void UTerUIButtonSkin::NativeConstruct()
{
	Super::NativeConstruct();
	UButton* Button = GetOwningButton();
	TerUIPalette::ClearButtonStyle(Button);
	if (Button)
	{
		Button->OnClicked.AddUniqueDynamic(this, &ThisClass::HandleButtonClicked);
		Button->OnHovered.AddUniqueDynamic(this, &ThisClass::RequestHighlightRefresh);
		Button->OnUnhovered.AddUniqueDynamic(this, &ThisClass::RequestHighlightRefresh);
		Button->OnPressed.AddUniqueDynamic(this, &ThisClass::RequestHighlightRefresh);
		Button->OnReleased.AddUniqueDynamic(this, &ThisClass::RequestHighlightRefresh);
		// --- 바깥 버튼이 입력을 받는다. 스킨 안의 버튼이 클릭을 가로채면 바깥 버튼의 OnClicked가 오지 않는다.
		SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	FillButtonSlot(this);
	if (Txt_DefaultLabel)
	{
		const bool bHasCustomContent = Slot_CustomContent && Slot_CustomContent->GetContent();
		Txt_DefaultLabel->SetVisibility(bHasCustomContent ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void UTerUIButtonSkin::NativeDestruct()
{
    if (UButton* Button = GetOwningButton())
    {
        Button->OnClicked.RemoveDynamic(this, &ThisClass::HandleButtonClicked);
        Button->OnHovered.RemoveDynamic(this, &ThisClass::RequestHighlightRefresh);
        Button->OnUnhovered.RemoveDynamic(this, &ThisClass::RequestHighlightRefresh);
        Button->OnPressed.RemoveDynamic(this, &ThisClass::RequestHighlightRefresh);
        Button->OnReleased.RemoveDynamic(this, &ThisClass::RequestHighlightRefresh);
    }
	Super::NativeDestruct();
}

void UTerUIButtonSkin::HandleButtonClicked()
{
	if (Style) { PlayStyleSound(Style->ClickSound); }
}

bool UTerUIButtonSkin::IsHighlightInputEnabled() const
{
    const UButton* Button = GetOwningButton();
    return Button && Button->GetIsEnabled();
}

bool UTerUIButtonSkin::ComputeHighlight() const
{
	const UButton* Button = GetOwningButton();
	if (!Button || !Button->GetIsEnabled()) { return false; }
	return Button->IsHovered() || Button->IsPressed() || Button->HasAnyUserFocus();
}

void UTerUIButtonSkin::ApplyVisuals()
{
	Super::ApplyVisuals();
	const UButton* Button = GetOwningButton();
	const bool bEnabled = !Button || Button->GetIsEnabled();
	FLinearColor Color = bWarning ? TerUIPalette::Warn() : TerUIPalette::Content(GetContentInversion());
	if (!bEnabled) { Color.A *= 0.4f; }
	// Text keeps the color set in the WBP; only a disabled button dims it.
	if (Txt_DefaultLabel) { Txt_DefaultLabel->SetRenderOpacity(bEnabled ? 1.f : 0.4f); }
	if (Slot_CustomContent)
	{
		ForEachContentWidget(Slot_CustomContent->GetContent(), [&Color](UWidget* Widget)
		{
			if (UImage* Image = Cast<UImage>(Widget)) { Image->SetColorAndOpacity(Color); }
		});
	}
}

// --- UTerUIRowSkin ----------------------------------------------------------------------------------------------------

UTerUIRowSkin* UTerUIRowSkin::Create(UUserWidget* Owner, UTerUISkinStyle* InStyle)
{
	UClass* RowClass = UTerUIStyleSettings::Get().RowSkinClass.Get();
	UTerUIRowSkin* Row = Owner && RowClass ? CreateWidget<UTerUIRowSkin>(Owner, RowClass) : nullptr;
	if (Row && InStyle) { Row->Style = InStyle; }
	return Row;
}

void UTerUIRowSkin::SetLabelText(const FText& InText)
{
	LabelText = InText;
	if (UTextBlock* Label = GetLabelTextBlock())
	{
		Label->SetText(LabelText);
	}
	if (Txt_Label)
	{
		Txt_Label->SetVisibility(LabelText.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

UTextBlock* UTerUIRowSkin::GetLabelTextBlock() const
{
	if (UTextBlock* Text = Cast<UTextBlock>(Txt_Label))
	{
		return Text;
	}
	const UUserWidget* LabelWidget = Cast<UUserWidget>(Txt_Label);
	return LabelWidget ? Cast<UTextBlock>(LabelWidget->GetWidgetFromName(TEXT("Txt_Label"))) : nullptr;
}

void UTerUIRowSkin::SetRowContent(UWidget* Content)
{
	SetContentForSlot(SlotControllerName, Content);
	ApplyVisuals();
}

UWidget* UTerUIRowSkin::GetRowContent() const
{
	return GetContentForSlot(SlotControllerName);
}

void UTerUIRowSkin::NativePreConstruct()
{
	// The row itself is hit-testable so hovering anywhere on it highlights it.
	SetVisibility(ESlateVisibility::Visible);
	SetLabelText(LabelText);
	if (Style) { SetContentPadding(Slot_Controller ? Slot_Controller->GetParent() : nullptr, Style->ContentPadding); }
	Super::NativePreConstruct();
}

bool UTerUIRowSkin::ComputeHighlight() const
{
	return HasFocusedDescendants() || IsHovered();
}

void UTerUIRowSkin::ApplyVisuals()
{
	Super::ApplyVisuals();
	const float Inversion = GetContentInversion();
	const FLinearColor Color = bWarning ? TerUIPalette::Warn() : TerUIPalette::Content(Inversion);
	if (UTextBlock* Label = GetLabelTextBlock()) { Label->SetColorAndOpacity(FSlateColor(Color)); }
	ForEachContentWidget(GetRowContent(), [Inversion, &Color](UWidget* Widget)
	{
		if (UTerUISkinWidget* Skin = Cast<UTerUISkinWidget>(Widget)) { Skin->SetParentInversion(Inversion); }
		else if (ITerUIInvertible* Invertible = Cast<ITerUIInvertible>(Widget)) { Invertible->SetSkinInversion(Inversion); }
		else if (UTextBlock* Text = Cast<UTextBlock>(Widget)) { Text->SetColorAndOpacity(FSlateColor(Color)); }
	});
}
