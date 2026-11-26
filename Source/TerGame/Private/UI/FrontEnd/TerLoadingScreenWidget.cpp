#include "UI/FrontEnd/TerLoadingScreenWidget.h"

#include "Blueprint/WidgetTree.h"
#include "CommonTextBlock.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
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

	SetVisibilityInternal(ESlateVisibility::SelfHitTestInvisible);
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
	if (!ErrorPanel && WidgetTree)
	{
		UOverlay* Host = Cast<UOverlay>(WidgetTree->RootWidget);
		if (!Host)
		{
			UWidget* Original = WidgetTree->RootWidget;
			Host = WidgetTree->ConstructWidget<UOverlay>();
			WidgetTree->RootWidget = Host;
			if (Original) Host->AddChildToOverlay(Original);
		}
		ErrorPanel = WidgetTree->ConstructWidget<UVerticalBox>();
		UOverlaySlot* ErrorSlot = Host->AddChildToOverlay(ErrorPanel);
		ErrorSlot->SetHorizontalAlignment(HAlign_Center);
		ErrorSlot->SetVerticalAlignment(VAlign_Center);
		ErrorText = WidgetTree->ConstructWidget<UTextBlock>();
		ErrorText->SetJustification(ETextJustify::Center);
		ErrorText->SetWrapTextAt(1000.f);
		ErrorPanel->AddChildToVerticalBox(ErrorText);
		MenuButton = WidgetTree->ConstructWidget<UButton>();
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(NSLOCTEXT("TerLoading", "ReturnToMenu", "Return to Main Menu"));
		Label->SetJustification(ETextJustify::Center);
		MenuButton->AddChild(Label);
		MenuButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ReturnToMainMenu);
		ErrorPanel->AddChildToVerticalBox(MenuButton);
		ErrorPanel->SetVisibility(ESlateVisibility::Collapsed);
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
	if (IndicatorMaterial.IsNull())
	{
		IndicatorMaterial = UTerUIStyleSettings::Get().DefaultLoadingIndicatorMaterial;
	}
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
	const UGameInstance* Instance = GetGameInstance();
	const ULoadingScreenManager* Loading = Instance ? Instance->GetSubsystem<ULoadingScreenManager>() : nullptr;
	const FString Failure = Loading ? Loading->GetLoadingFailure() : FString();
	if (!Failure.IsEmpty())
	{
		if (DisplayedFailure != Failure && ErrorPanel)
		{
			DisplayedFailure = Failure;
			ErrorText->SetText(FText::FromString(TEXT("Loading failed\n\n") + Failure));
			ErrorPanel->SetVisibility(ESlateVisibility::Visible);
			if (LoadingIndicator) LoadingIndicator->SetVisibility(ESlateVisibility::Collapsed);
			if (ReasonText) ReasonText->SetVisibility(ESlateVisibility::Collapsed);
			if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
			{
				FInputModeUIOnly InputMode;
				InputMode.SetWidgetToFocus(MenuButton->TakeWidget());
				PC->SetInputMode(InputMode);
				PC->bShowMouseCursor = true;
				MenuButton->SetKeyboardFocus();
			}
		}
		return;
	}
	if constexpr (ShowsLoadingReason())
	{
		const UGameInstance* GameInstance = GetGameInstance();
		const ULoadingScreenManager* Manager = GameInstance ? GameInstance->GetSubsystem<ULoadingScreenManager>() : nullptr;
		const FString Reason = Manager ? Manager->GetDebugReasonForShowingOrHidingLoadingScreen() : FString();
		// Keep the last reason when the manager has none (it is only updated while it evaluates the screen).
		if (ReasonText && !Reason.IsEmpty()) { ReasonText->SetText(FText::FromString(Reason)); }
	}
}

void UTerLoadingScreenWidget::ReturnToMainMenu()
{
	const TSoftObjectPtr<UWorld>& MenuMap = UTerUIStyleSettings::Get().MainMenuMap;
	if (MenuMap.IsNull())
	{
		return;
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PC->SetPause(false);
		PC->bShowMouseCursor = false;
		PC->SetInputMode(FInputModeGameOnly());
	}
	UGameplayStatics::OpenLevelBySoftObjectPtr(this, MenuMap, true);
}
