#include "UI/FrontEnd/TerLoadingScreenWidget.h"

#include "Blueprint/WidgetTree.h"
#include "CommonTextBlock.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Engine/GameInstance.h"
#include "LoadingScreenManager.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerLoadingScreenWidget)

UTerLoadingScreenWidget::UTerLoadingScreenWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	IndicatorMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Ter/UI/LoadingScreen/M_TerLoadingMorph.M_TerLoadingMorph")));
	static ConstructorHelpers::FClassFinder<UCommonTextStyle> TextStyle(TEXT("/Game/Ter/UI/Style/CTS_BodySmall"));
	ReasonTextStyle = TextStyle.Class;
	SetVisibilityInternal(ESlateVisibility::HitTestInvisible);
}

TSharedRef<SWidget> UTerLoadingScreenWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("LoadingRoot"));
		WidgetTree->RootWidget = Root;

		Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
		Backdrop->SetBrushColor(FLinearColor::Black);
		UOverlaySlot* BackdropSlot = Root->AddChildToOverlay(Backdrop);
		BackdropSlot->SetHorizontalAlignment(HAlign_Fill); BackdropSlot->SetVerticalAlignment(VAlign_Fill);

		USizeBox* IndicatorBounds = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("IndicatorBounds"));
		IndicatorBounds->SetWidthOverride(IndicatorSize.X); IndicatorBounds->SetHeightOverride(IndicatorSize.Y);
		LoadingIndicator = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("LoadingIndicator"));
		IndicatorBounds->AddChild(LoadingIndicator);
		UOverlaySlot* IndicatorSlot = Root->AddChildToOverlay(IndicatorBounds);
		IndicatorSlot->SetHorizontalAlignment(HAlign_Right); IndicatorSlot->SetVerticalAlignment(VAlign_Bottom);
		IndicatorSlot->SetPadding(FMargin(0.f, 0.f, IndicatorMargin.X, IndicatorMargin.Y));

		ReasonText = WidgetTree->ConstructWidget<UCommonTextBlock>(UCommonTextBlock::StaticClass(), TEXT("ReasonText"));
		ReasonText->SetJustification(ETextJustify::Center);
		UOverlaySlot* ReasonSlot = Root->AddChildToOverlay(ReasonText);
		ReasonSlot->SetHorizontalAlignment(HAlign_Center); ReasonSlot->SetVerticalAlignment(VAlign_Bottom);
		ReasonSlot->SetPadding(FMargin(0.f, 0.f, 0.f, IndicatorMargin.Y));
	}
	return Super::RebuildWidget();
}

void UTerLoadingScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (LoadingIndicator)
	{
		// The loading screen appears before streaming can finish, so the material is loaded synchronously.
		if (UMaterialInterface* Material = IndicatorMaterial.LoadSynchronous()) { LoadingIndicator->SetBrushFromMaterial(Material); }
		LoadingIndicator->SetDesiredSizeOverride(IndicatorSize);
	}
	if (ReasonText)
	{
		if (ReasonTextStyle) { ReasonText->SetStyle(ReasonTextStyle); }
		// Release builds never show why the loading screen is up.
		ReasonText->SetVisibility(ShowsLoadingReason() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	RefreshReason();
}

void UTerLoadingScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshReason();
}

void UTerLoadingScreenWidget::RefreshReason()
{
	if constexpr (ShowsLoadingReason())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const ULoadingScreenManager* Manager = GameInstance ? GameInstance->GetSubsystem<ULoadingScreenManager>() : nullptr;
		const FString Reason = Manager ? Manager->GetDebugReasonForShowingOrHidingLoadingScreen() : FString();
		// Keep the last reason when the manager has none (it is only updated while it evaluates the screen).
		if (ReasonText && !Reason.IsEmpty()) { ReasonText->SetText(FText::FromString(Reason)); }
	}
}
