#pragma once

#include "UI/Acquisition/TerAcquisitionBannerTypes.h"
#include "UI/TerUIUserWidget.h"
#include "TerAcquisitionBannerEntryWidget.generated.h"

class UWidgetAnimation;
class USizeBox;
class UCommonTextBlock;
class UTerItemEntryViewModel;
class UTerAcquisitionBannerEntryWidget;

DECLARE_DELEGATE_OneParam(FTerAcquisitionBannerEntryLeft, UTerAcquisitionBannerEntryWidget*);

/** One Minor banner line. The entry WBP owns its layout, styles and animations. */
UCLASS(Abstract, Blueprintable, meta=(DisableNativeTick))
class TERGAME_API UTerAcquisitionBannerEntryWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	/** Fills the line. bAppear plays EntryAppear (a line that just arrived). */
	void SetEntry(const FTerAcquisitionBannerEntry& Entry, bool bAppear);

	/** Plays EntryDisappear and calls OnLeft when it ends. Returns false when the WBP has none (the caller removes the line now). */
	bool PlayDisappear(FTerAcquisitionBannerEntryLeft OnLeft);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Applies the acquired entry and resets the presentation of the pooled widget. */
	UFUNCTION(BlueprintImplementableEvent, Category="Acquisition Banner")
	void OnEntryUpdated(const FTerAcquisitionBannerEntry& Entry);

	/** Prepares the presentation for the upcoming disappear animation. */
	UFUNCTION(BlueprintImplementableEvent, Category="Acquisition Banner")
	void OnEntryLeaving();

	/** Gives the Blueprint the active disappear animation's normalized progress. Native code handles completion. */
	UFUNCTION(BlueprintImplementableEvent, Category="Acquisition Banner")
	void OnEntryDisappearProgress(float Progress);

	/** Optional WBP animation played once when the line arrives (e.g. fade in while rising from below). */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> EntryAppear;

	/** Optional WBP animation played when the line expires or is pushed out; the line is removed when it ends. */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> EntryDisappear;

	// --- 목록 행의 실제 레이아웃 높이와 수량 표시 -----------------------------
	UPROPERTY(Transient, BlueprintReadOnly, Category="Acquisition Banner", meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> EntryHeightBox;

	UPROPERTY(Transient, meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> MultiplyText;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Acquisition Banner", meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> QuantityText;

private:
	UFUNCTION()
	void HandleDisappearFinished();

	UPROPERTY(Transient)
	TObjectPtr<UTerItemEntryViewModel> EntryViewModel;

	FTerAcquisitionBannerEntryLeft PendingLeft;
	float LeavingHeight = 0.0f;
};
