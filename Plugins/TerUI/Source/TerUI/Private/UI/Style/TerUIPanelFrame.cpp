#include "UI/Style/TerUIPanelFrame.h"

#include "Animation/WidgetAnimation.h"
#include "CommonTextBlock.h"
#include "Components/Image.h"
#include "Components/NamedSlot.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Components/WidgetSwitcher.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/Style/TerUISkinWidget.h"
#include "UI/Style/TerUIStyleSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerUIPanelFrame)

namespace
{
	/** Skins shown under Root, top to bottom: inactive switcher pages and collapsed widgets are skipped. */
	void CollectShownSkins(UWidget* Widget, TArray<UTerUISkinWidget*>& OutSkins)
	{
		if (!Widget || Widget->GetVisibility() == ESlateVisibility::Collapsed || Widget->GetVisibility() == ESlateVisibility::Hidden) { return; }
		if (UTerUISkinWidget* Skin = Cast<UTerUISkinWidget>(Widget))
		{
			OutSkins.Add(Skin);
			// A row's own controller can hold nested skins (key buttons); they boot with the row.
			return;
		}
		if (const UWidgetSwitcher* Switcher = Cast<UWidgetSwitcher>(Widget))
		{
			CollectShownSkins(Switcher->GetActiveWidget(), OutSkins);
			return;
		}
		if (const UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index) { CollectShownSkins(Panel->GetChildAt(Index), OutSkins); }
		}
	}
}

UTerUIPanelFrame::UTerUIPanelFrame(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetVisibilityInternal(ESlateVisibility::SelfHitTestInvisible);
}

void UTerUIPanelFrame::NativePreConstruct()
{
	Super::NativePreConstruct();
	SurfaceMaterial = nullptr;
	PatternMaterial = nullptr;
	ApplyStyle();
}

void UTerUIPanelFrame::NativeConstruct()
{
	Super::NativeConstruct();
	AppliedSize = FVector2D::ZeroVector;
	LastTickFrame = 0;
	// The intro starts on the first tick, so a frame constructed while hidden (a closed popup) plays it when shown.
	if (bPlayIntroOnConstruct)
	{
		bIntroPending = true;
		SetUnfoldAlpha(0.f);
	}
}

void UTerUIPanelFrame::ApplyStyle()
{
	if (Bg_Surface)
	{
		if (Style && Style->BaseMaterial) { Bg_Surface->SetBrushFromMaterial(Style->BaseMaterial); }
		SurfaceMaterial = Bg_Surface->GetDynamicMaterial();
		if (SurfaceMaterial && ChamferSize >= 0.f) { SurfaceMaterial->SetScalarParameterValue(TEXT("ChamferSize"), ChamferSize); }
	}
	if (Img_GridPattern) { PatternMaterial = Img_GridPattern->GetDynamicMaterial(); }
	if (Deco_Corners) { Deco_Corners->SetVisibility(bShowCornerCross ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed); }
	// The style's content padding goes on the container that holds the header and the content slot.
	UWidget* ContentContainer = Slot_PanelContent ? Slot_PanelContent->GetParent() : nullptr;
	if (UOverlaySlot* ContentSlot = Style && ContentContainer ? Cast<UOverlaySlot>(ContentContainer->Slot) : nullptr)
	{
		ContentSlot->SetPadding(Style->ContentPadding);
	}
	SetHeaderTitle(HeaderTitle);
}

void UTerUIPanelFrame::SetHeaderTitle(const FText& InTitle)
{
	HeaderTitle = InTitle;
	if (Txt_Header)
	{
		Txt_Header->SetText(HeaderTitle);
		Txt_Header->SetVisibility(HeaderTitle.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (Img_HeaderDivider) { Img_HeaderDivider->SetVisibility(HeaderTitle.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible); }
}

void UTerUIPanelFrame::SetUnfoldAlpha(const float InAlpha)
{
	UnfoldAlpha = InAlpha;
	for (UImage* Layer : {Bg_Surface.Get(), Img_GridPattern.Get()})
	{
		if (!Layer) { continue; }
		Layer->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		Layer->SetRenderScale(FVector2D(1.f, FMath::Max(UnfoldAlpha, 0.f)));
	}
}

void UTerUIPanelFrame::PlayIntro()
{
	if (Anim_Intro) { PlayAnimation(Anim_Intro); }
	else { SetUnfoldAlpha(1.f); }
	PendingBoots.Reset();
	BootElapsed = 0.f;
	IntroBootStart = BootStartTime;
	QueueBoot(nullptr, BootStartTime);
}

void UTerUIPanelFrame::PlayBoot(UWidget* Root)
{
	// A page change during the intro waits for the intro's boot phase; later it starts at once.
	QueueBoot(Root, FMath::Max(IntroBootStart - BootElapsed, 0.f));
}

void UTerUIPanelFrame::QueueBoot(UWidget* Root, const float StartDelay)
{
	TArray<UTerUISkinWidget*> Skins;
	CollectShownSkins(Root ? Root : (Slot_PanelContent ? Slot_PanelContent->GetContent() : nullptr), Skins);
	for (int32 Index = 0; Index < Skins.Num(); ++Index)
	{
		UTerUISkinWidget* Skin = Skins[Index];
		Skin->PrepareBoot();
		PendingBoots.RemoveAll([Skin](const FPendingBoot& Boot) { return Boot.Skin.Get() == Skin; });
		PendingBoots.Add({Skin, BootElapsed + StartDelay + Index * BootStagger});
	}
}

void UTerUIPanelFrame::UpdateMaterialSizes()
{
	const FVector2D Size = Bg_Surface ? Bg_Surface->GetCachedGeometry().GetLocalSize()
		: Img_GridPattern ? Img_GridPattern->GetCachedGeometry().GetLocalSize() : FVector2D::ZeroVector;
	if (Size.Equals(AppliedSize, 0.5)) { return; }
	AppliedSize = Size;
	const FLinearColor SizeValue(Size.X, Size.Y, 0.f, 0.f);
	if (SurfaceMaterial) { SurfaceMaterial->SetVectorParameterValue(TEXT("Size"), SizeValue); }
	if (PatternMaterial) { PatternMaterial->SetVectorParameterValue(TEXT("Size"), SizeValue); }
}

void UTerUIPanelFrame::NativeTick(const FGeometry& MyGeometry, const float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const uint64 Frame = GFrameCounter;
	if (bPlayIntroOnConstruct && LastTickFrame != 0 && Frame > LastTickFrame + 1) { bIntroPending = true; }
	LastTickFrame = Frame;
	if (bIntroPending)
	{
		bIntroPending = false;
		PlayIntro();
	}
	UpdateMaterialSizes();
	if (PendingBoots.IsEmpty()) { return; }
	BootElapsed += InDeltaTime;
	for (int32 Index = PendingBoots.Num() - 1; Index >= 0; --Index)
	{
		if (PendingBoots[Index].Delay > BootElapsed) { continue; }
		if (UTerUISkinWidget* Skin = PendingBoots[Index].Skin.Get()) { Skin->PlayBoot(); }
		PendingBoots.RemoveAtSwap(Index);
	}
}
