#pragma once

#include "FieldNotificationId.h"
#include "UI/Acquisition/TerAcquisitionBannerTypes.h"
#include "UI/TerUIUserWidget.h"
#include "TerAcquisitionBannerWidget.generated.h"

class UCommonTextBlock;
class UDynamicEntryBox;
class UImage;
class UTerAcquisitionBannerSettings;
class UTerAcquisitionBannerEntryWidget;
class UTerAcquisitionBannerViewModel;
class UWidgetAnimation;

UCLASS(Abstract, Blueprintable, meta=(DisableNativeTick))
class TERGAME_API UTerAcquisitionBannerWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category="Acquisition Banner")
	ETerAcquisitionBannerKind BannerKind = ETerAcquisitionBannerKind::Minor;

	UPROPERTY(EditDefaultsOnly, Category="Acquisition Banner")
	TObjectPtr<UTerAcquisitionBannerSettings> BannerSettings;

	/** Existing Major background brush, tinted by the item grade. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> BackgroundImage;

	/** Major item name. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> MajorLabel;

	/** Major item description; collapsed when the item has none. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> MajorDescription;

	/** Major item icon (UI fragment Icon, loaded asynchronously); collapsed when the item has none. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> MajorIcon;

	/** Minor lines. Its EntryWidgetClass (a UTerAcquisitionBannerEntryWidget WBP) owns the line layout. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UDynamicEntryBox> MinorEntryBox;

	/** Optional WBP animation played each time a new Major item is shown (e.g. unfold from the center, text flash). */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> MajorAppear;

	/** Optional WBP animation played before the shown Major item leaves; the next item (or hiding) waits for it. */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> MajorDisappear;

private:
	void HandleBannerChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId);
	void RefreshBanner();
	void RefreshMajor();
	void ShowMajor(const FTerAcquisitionBannerEntry& Entry);
	void RefreshMinorEntries();
	void HandleMinorEntryLeft(UTerAcquisitionBannerEntryWidget* Widget);
	void UpdateBannerVisibility();

	UFUNCTION()
	void HandleMajorDisappearFinished();

	UPROPERTY(Transient)
	TObjectPtr<UTerAcquisitionBannerViewModel> BannerViewModel;

	/** Minor line widgets on screen, oldest first, with the Serial of the line each shows. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerAcquisitionBannerEntryWidget>> MinorWidgets;
	TArray<int32> MinorSerials;

	/** Minor lines playing their disappear animation; removed from the entry box when it ends. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerAcquisitionBannerEntryWidget>> LeavingMinorWidgets;

	/** Serial of the Major item on screen (0 = none). */
	int32 ShownMajorSerial = 0;
	bool bMajorLeaving = false;
	bool bMajorFinishBound = false;

	/** Newest Minor line Serial already given a widget; later lines are new arrivals. */
	int32 LastMinorSerial = 0;
};
