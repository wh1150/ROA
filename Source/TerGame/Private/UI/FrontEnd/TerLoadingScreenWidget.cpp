#include "UI/FrontEnd/TerLoadingScreenWidget.h"

#include "Blueprint/WidgetTree.h"
#include "CommonTextBlock.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "LoadingScreenManager.h"
#include "Materials/MaterialInterface.h"
#include "UI/Style/TerUIStyleSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerLoadingScreenWidget)

UTerLoadingScreenWidget::UTerLoadingScreenWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	IndicatorMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Ter/UI/LoadingScreen/M_TerLoadingMorph.M_TerLoadingMorph")));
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
		LoadingIndicator->SetDesiredSizeOverride(IndicatorSize);
	}
	if (ReasonText)
	{
		// Release builds never show why the loading screen is up.
		ReasonText->SetVisibility(ShowsLoadingReason() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	ResolveVisualAssets();
	RefreshReason();
}

void UTerLoadingScreenWidget::NativeDestruct()
{
	if (VisualAssetLoadHandle.IsValid() && !VisualAssetLoadHandle->HasLoadCompleted())
	{
		VisualAssetLoadHandle->CancelHandle();
	}
	VisualAssetLoadHandle.Reset();
	Super::NativeDestruct();
}

void UTerLoadingScreenWidget::ResolveVisualAssets()
{
	TArray<FSoftObjectPath> Paths;
	if (LoadingIndicator && !IndicatorMaterial.IsNull())
	{
		if (UMaterialInterface* Material = IndicatorMaterial.Get())
		{
			LoadingIndicator->SetBrushFromMaterial(Material);
		}
		else
		{
			Paths.AddUnique(IndicatorMaterial.ToSoftObjectPath());
		}
	}

	if (ReasonText)
	{
		const TSoftClassPtr<UCommonTextStyle>& Style = UTerUIStyleSettings::Get().BodySmallTextStyle;
		if (!ReasonTextStyle)
		{
			ReasonTextStyle = Style.Get();
			if (!ReasonTextStyle && !Style.IsNull()) { Paths.AddUnique(Style.ToSoftObjectPath()); }
		}
		if (ReasonTextStyle) { ReasonText->SetStyle(ReasonTextStyle); }
	}

	if (!Paths.IsEmpty() && !VisualAssetLoadHandle.IsValid())
	{
		VisualAssetLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
			Paths, FStreamableDelegate::CreateUObject(this, &ThisClass::HandleVisualAssetsLoaded));
	}
}

void UTerLoadingScreenWidget::HandleVisualAssetsLoaded()
{
	VisualAssetLoadHandle.Reset();
	if (LoadingIndicator)
	{
		if (UMaterialInterface* Material = IndicatorMaterial.Get())
		{
			LoadingIndicator->SetBrushFromMaterial(Material);
		}
	}
	if (ReasonText && !ReasonTextStyle)
	{
		ReasonTextStyle = UTerUIStyleSettings::Get().BodySmallTextStyle.Get();
	}
	if (ReasonText && ReasonTextStyle) { ReasonText->SetStyle(ReasonTextStyle); }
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
