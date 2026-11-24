#pragma once

#include "FieldNotificationId.h"
#include "UI/Acquisition/TerAcquisitionBannerTypes.h"
#include "UI/TerUIUserWidget.h"
#include "TerAcquisitionBannerWidget.generated.h"

class UCommonTextBlock;
class UCommonTextStyle;
class UHorizontalBox;
class UImage;
class UTerAcquisitionBannerSettings;
class UTerAcquisitionBannerViewModel;
class UVerticalBox;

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

	/** Minor row item name ("+ Name"). */
	UPROPERTY(EditDefaultsOnly, Category="Acquisition Banner")
	TSubclassOf<UCommonTextStyle> MinorTextStyle;

	/** Minor row quantity ("×N"), usually smaller than the name. Falls back to MinorTextStyle. */
	UPROPERTY(EditDefaultsOnly, Category="Acquisition Banner")
	TSubclassOf<UCommonTextStyle> MinorQuantityStyle;

	/** Major item name. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> MajorLabel;

	/** Major item description; collapsed when the item has none. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> MajorDescription;

	/** Major item icon (UI fragment Icon, loaded asynchronously); collapsed when the item has none. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> MajorIcon;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> MinorEntries;

private:
	void HandleBannerChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId);
	void RefreshBanner();
	void RefreshMajor(const FTerAcquisitionBannerEntry& Entry);
	void RefreshMinorRows();

	UPROPERTY(Transient)
	TObjectPtr<UTerAcquisitionBannerViewModel> BannerViewModel;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHorizontalBox>> MinorRows;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UCommonTextBlock>> MinorNames;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UCommonTextBlock>> MinorQuantities;
};
