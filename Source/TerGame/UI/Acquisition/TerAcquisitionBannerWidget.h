#pragma once

#include "FieldNotificationId.h"
#include "UI/Acquisition/TerAcquisitionBannerTypes.h"
#include "UI/TerUIUserWidget.h"
#include "TerAcquisitionBannerWidget.generated.h"

class UCommonTextBlock;
class UCommonTextStyle;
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

	UPROPERTY(EditDefaultsOnly, Category="Acquisition Banner")
	TSubclassOf<UCommonTextStyle> MinorTextStyle;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> MajorLabel;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> MinorEntries;

private:
	void HandleBannerChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId);
	void RefreshBanner();
	void RefreshMinorRows();

	UPROPERTY(Transient)
	TObjectPtr<UTerAcquisitionBannerViewModel> BannerViewModel;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UCommonTextBlock>> MinorRows;
};
