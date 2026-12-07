#pragma once

#include "MVVMViewModelBase.h"
#include "TerObjectiveViewModel.generated.h"

class APlayerController;
class UTerObjectiveTrackerComponent;

USTRUCT(BlueprintType)
struct TERGAME_API FTerObjectiveViewEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FName ObjectiveId;
	UPROPERTY(BlueprintReadOnly)
	FText Title;
	UPROPERTY(BlueprintReadOnly)
	int32 Count = 0;
	UPROPERTY(BlueprintReadOnly)
	int32 RequiredCount = 1;
	UPROPERTY(BlueprintReadOnly)
	bool bCompleted = false;
	UPROPERTY(BlueprintReadOnly)
	FName TargetId;
	UPROPERTY(BlueprintReadOnly)
	FName MarkerTargetId;
	UPROPERTY(BlueprintReadOnly)
	bool bShowMarker = false;

	UPROPERTY(BlueprintReadOnly)
	FText Description;

	UPROPERTY(BlueprintReadOnly)
	bool bShowCount = false;
};

UCLASS(BlueprintType)
class TERGAME_API UTerObjectiveViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Objective")
	bool StartListening(APlayerController* PlayerController);

	UFUNCTION(BlueprintCallable, Category="Objective")
	void StopListening();

	UFUNCTION(BlueprintCallable, Category="Objective")
	void ReleaseCompleted(FName ObjectiveId);

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Objective")
	TArray<FTerObjectiveViewEntry> Entries;

protected:
	virtual void BeginDestroy() override;

private:
	void HandleObjectivesChanged();
	void ProcessPendingChanges();
	void RebuildEntries();

	TWeakObjectPtr<UTerObjectiveTrackerComponent> Tracker;
	FDelegateHandle ObjectivesChangedHandle;
	TSet<FName> PendingReleases;
	bool bProcessingChanges = false;
	bool bRebuildRequested = false;
};
