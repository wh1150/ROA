#pragma once

#include "UI/Acquisition/TerAcquisitionBannerTypes.h"
#include "UI/TerUIUserWidget.h"
#include "TerAcquisitionBannerEntryWidget.generated.h"

class UCommonTextBlock;
class UImage;
class USizeBox;
class UWidgetAnimation;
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
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** For extra presentation in the WBP (icon, rarity). Called after the bound texts are filled. */
	UFUNCTION(BlueprintImplementableEvent, Category="Acquisition Banner")
	void OnEntryUpdated(const FTerAcquisitionBannerEntry& Entry);

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> NameText;

	/** "×N"; collapsed when the quantity is not positive. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> QuantityText;

	/** Thin line below the text, tinted with the item grade. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> GradeUnderline;

	/** Outer box that reserves the row height and spacing while the entry leaves. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> EntryHeightBox;

	/** Optional WBP animation played once when the line arrives (e.g. fade in while rising from below). */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> EntryAppear;

	/** Optional WBP animation played when the line expires or is pushed out; the line is removed when it ends. */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> EntryDisappear;

private:
	UFUNCTION()
	void HandleDisappearFinished();

	FTerAcquisitionBannerEntryLeft PendingLeft;
	float LeavingHeight = 0.0f;
};
