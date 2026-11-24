#pragma once

#include "GameFramework/GameplayMessageSubsystem.h"
#include "MVVMViewModelBase.h"
#include "TimerManager.h"
#include "UI/Acquisition/TerAcquisitionBannerTypes.h"
#include "TerAcquisitionBannerViewModel.generated.h"

class APlayerController;
class UTerAcquisitionBannerSettings;
class UWorld;
struct FTerItemAcquiredMessage;

UCLASS(BlueprintType)
class TERGAME_API UTerAcquisitionBannerViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

protected:
	virtual void BeginDestroy() override;

private:
	friend class UTerAcquisitionBannerWidget;

	void StartListening(
		APlayerController* PlayerController,
		const UTerAcquisitionBannerSettings& BannerSettings,
		ETerAcquisitionBannerKind InKind);
	void StopListening();
	void HandleAcquisition(FGameplayTag Channel, const FTerItemAcquiredMessage& Message);
	void AdvanceMajor();
	void AddMinorLines(TArray<FText>&& Lines);
	void ExpireMinorLines();
	void ScheduleMinorExpiry();

	UPROPERTY(BlueprintReadOnly, FieldNotify, Transient, Category="Acquisition Banner", meta=(AllowPrivateAccess="true"))
	FText MajorText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Transient, Category="Acquisition Banner", meta=(AllowPrivateAccess="true"))
	TArray<FText> MinorTexts;

	UPROPERTY(Transient)
	TObjectPtr<const UTerAcquisitionBannerSettings> Settings;

	TWeakObjectPtr<APlayerController> OwnerController;
	TWeakObjectPtr<UWorld> TimerWorld;
	FGameplayMessageListenerHandle AcquisitionListener;
	FTimerHandle ExpiryTimer;
	ETerAcquisitionBannerKind Kind = ETerAcquisitionBannerKind::Minor;
	TArray<FText> MajorQueue;

	// One deadline per visible line, in the same order as MinorTexts.
	TArray<double> MinorExpiryTimes;
};
