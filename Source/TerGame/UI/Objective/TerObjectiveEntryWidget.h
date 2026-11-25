#pragma once

#include "Types/WidgetActiveTimerDelegate.h"
#include "UI/TerUIUserWidget.h"
#include "UI/Viewmodel/TerObjectiveViewModel.h"
#include "TerObjectiveEntryWidget.generated.h"

class FActiveTimerHandle;
class UCommonTextBlock;
class USizeBox;
class UTerObjectiveEntryWidget;
class UWidgetAnimation;

DECLARE_DELEGATE_OneParam(FTerObjectiveEntryLeft, UTerObjectiveEntryWidget*);

UCLASS(Blueprintable)
class TERGAME_API UTerObjectiveEntryWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	void SetEntry(const FTerObjectiveViewEntry& Entry, UTerObjectiveViewModel* ViewModel);

	/** A newly added line: grows RevealBox from 0 height (the panel border grows with it) and plays ObjectiveAppear. */
	void PlayAppear();

	/**
	 * A line leaving the panel: plays ObjectiveDisappear, then shrinks RevealBox to 0 height, then calls OnLeft.
	 * Returns false when the WBP has neither (the caller removes the line now).
	 */
	bool PlayLeave(FTerObjectiveEntryLeft OnLeft);

	UFUNCTION(BlueprintCallable, Category="Objective")
	void NotifyCompletionPresented();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;

	/** Optional SizeBox around the line content; its height is animated so the panel border grows and shrinks. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> RevealBox;

	/** Seconds for RevealBox to open or close. */
	UPROPERTY(EditDefaultsOnly, Category="Objective|Animation", meta=(ClampMin="0"))
	float RevealDuration = 0.2f;

	/** Optional WBP animation played when the line is added (e.g. text rising from below after the box opens). */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> ObjectiveAppear;

	/** Optional WBP animation played before the box closes when the line leaves. */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> ObjectiveDisappear;

	UFUNCTION(BlueprintImplementableEvent, Category="Objective")
	void OnEntryUpdated(const FTerObjectiveViewEntry& Entry);

	UFUNCTION(BlueprintNativeEvent, Category="Objective")
	void OnEntryCompleted();

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> TitleText;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> CountText;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> DescriptionText;

private:
	UFUNCTION()
	void HandleDisappearFinished();

	void StartReveal(bool bOpen);
	EActiveTimerReturnType TickReveal(double CurrentTime, float DeltaTime);
	void StopReveal();
	void FinishLeave();

	TWeakObjectPtr<UTerObjectiveViewModel> ObjectiveViewModel;
	FName ObjectiveId;
	bool bCompleted = false;

	FTerObjectiveEntryLeft PendingLeft;
	TSharedPtr<FActiveTimerHandle> RevealTimer;
	float RevealElapsed = 0.0f;
	bool bRevealOpening = true;
	bool bLeaving = false;
};
