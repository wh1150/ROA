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
	void AddMinorLines(TArray<FTerAcquisitionBannerEntry>&& Lines);
	void ExpireMinorLines();
	void ScheduleMinorExpiry();

	/** Quantity 0 when no Major banner is showing. */
	UPROPERTY(BlueprintReadOnly, FieldNotify, Transient, Category="Acquisition Banner", meta=(AllowPrivateAccess="true"))
	FTerAcquisitionBannerEntry MajorEntry;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Transient, Category="Acquisition Banner", meta=(AllowPrivateAccess="true"))
	TArray<FTerAcquisitionBannerEntry> MinorEntries;

	UPROPERTY(Transient)
	TObjectPtr<const UTerAcquisitionBannerSettings> Settings;

	TWeakObjectPtr<APlayerController> OwnerController;
	TWeakObjectPtr<UWorld> TimerWorld;
	FGameplayMessageListenerHandle AcquisitionListener;
	FTimerHandle ExpiryTimer;
	ETerAcquisitionBannerKind Kind = ETerAcquisitionBannerKind::Minor;
	TArray<FTerAcquisitionBannerEntry> MajorQueue;
	int32 NextSerial = 0;

	// One deadline per visible line, in the same order as MinorEntries.
	TArray<double> MinorExpiryTimes;
};
