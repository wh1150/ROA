#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TerLoadingScreenWidget.generated.h"

class UBorder;
class UCommonTextBlock;
class UCommonTextStyle;
class UImage;
class UMaterialInterface;
class UButton;
class UTextBlock;
class UVerticalBox;
struct FStreamableHandle;

/**
 * Ter loading screen shown by CommonLoadingScreen (DefaultGame.ini LoadingScreenWidget): black backdrop,
 * an endless morphing indicator in the bottom-right corner and, outside Shipping/Test builds, the loading
 * screen manager's reason text at the bottom center.
 * Builds its own tree when the Widget Blueprint has no designer root; designer widgets with the same names bind instead.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerLoadingScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UTerLoadingScreenWidget(const FObjectInitializer& ObjectInitializer);

	/** UI material drawn as the endless indicator (circle -> triangle -> square morph). */
	UPROPERTY(EditAnywhere, Category="Ter|LoadingScreen")
	TSoftObjectPtr<UMaterialInterface> IndicatorMaterial;

	UPROPERTY(EditAnywhere, Category="Ter|LoadingScreen")
	FVector2D IndicatorSize = FVector2D(56.f, 56.f);

	/** Distance of the indicator from the bottom-right corner. */
	UPROPERTY(EditAnywhere, Category="Ter|LoadingScreen")
	FVector2D IndicatorMargin = FVector2D(64.f, 56.f);

	UPROPERTY(EditAnywhere, Category="Ter|LoadingScreen")
	TSubclassOf<UCommonTextStyle> ReasonTextStyle;

	/** True when the reason text is compiled in (every build except Shipping and Test). */
	static constexpr bool ShowsLoadingReason()
	{
#if UE_BUILD_SHIPPING || UE_BUILD_TEST
		return false;
#else
		return true;
#endif
	}

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UBorder> Backdrop;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UImage> LoadingIndicator;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UCommonTextBlock> ReasonText;

private:
	friend class FTerLoadingErrorPresentationTest;
	void ResolveVisualAssets();
	void HandleVisualAssetsLoaded();
	void RefreshReason();
	UFUNCTION() void ReturnToMainMenu();
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> ErrorPanel;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ErrorText;
	UPROPERTY(Transient) TObjectPtr<UButton> MenuButton;
	FString DisplayedFailure;

	TSharedPtr<FStreamableHandle> VisualAssetLoadHandle;
};
