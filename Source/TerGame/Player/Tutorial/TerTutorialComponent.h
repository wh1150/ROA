#pragma once

#include "Components/ActorComponent.h"
#include "Containers/Ticker.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/Tutorial/TerUIGuideTypes.h"
#include "Save/TerSaveSectionParticipant.h"
#include "TerTutorialComponent.generated.h"

class ATerPlayerController;
class IInputProcessor;
class ULocalPlayer;
class UTerInventoryScreen;
class UTerUIActivatableWidget;
struct FTerItemAcquiredMessage;
struct FTerPopupResponseMessage;
struct FTerRestPointActivatedMessage;

UENUM(BlueprintType)
enum class ETerTutorialTrigger : uint8
{
	EquipmentPickedUp,
	RestPointActivated,
	RestMenuActivated
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerTutorialRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tutorial")
	ETerTutorialTrigger Trigger = ETerTutorialTrigger::EquipmentPickedUp;

	/** Seconds of game time to wait after the trigger before starting this row. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tutorial", meta=(ClampMin="0.0", Units="s"))
	float TriggerDelaySeconds = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tutorial")
	FName PopupId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tutorial", meta=(Categories="Ter.UI.Screen"))
	FGameplayTag Screen;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tutorial", meta=(Categories="Ter.Item.Equipment.Slot"))
	FGameplayTag InventoryEntrySlot;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tutorial")
	FName GuideId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tutorial", meta=(Categories="Ter.Feature"))
	FGameplayTagContainer UnlockFeatures;
};

USTRUCT()
struct FTerTutorialSaveData
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FName> CompletedTutorials;
};

UCLASS(BlueprintType, ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerTutorialComponent : public UActorComponent, public ITerSaveSectionParticipant
{
	GENERATED_BODY()

public:
	UTerTutorialComponent();

	bool IsTutorialCompleted(FName TutorialId) const;
	bool IsGuideActive() const;

	UFUNCTION(BlueprintPure, Category="UI Guide")
	bool IsUIActionAllowed(FGameplayTag Action, FName TargetId) const;

	UFUNCTION(BlueprintPure, Category="UI Guide")
	bool IsUIActionHighlighted(FGameplayTag Action, FName TargetId) const;

	bool CanCloseScreen() const;
	void NotifyUIActionPerformed(FGameplayTag Action, FName TargetId);
	void NotifyScreenClosed(FGameplayTag Screen);
	FGuid GetPendingInventoryEntryRunId() const;
	void NotifyInventoryEntryResult(FGuid RunId, bool bEntered);
	const FTerUIGuideStep* GetCurrentGuideStep() const;
	// --- 진행 중인 가이드의 화면(Ter.UI.Screen.*). 텍스트 박스가 붙을 위젯을 이 화면에서 찾는다.
	FGameplayTag GetActiveGuideScreen() const { return ActiveGuideScreen; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class UTerInventoryScreen;
	DECLARE_DELEGATE(FTerUIGuideFinished);

	virtual FName GetSaveCategory() const override;
	virtual FName GetSaveSectionName() const override;
	virtual int32 GetSaveSectionVersion() const override;
	virtual bool CaptureSaveData(FString& OutDataJson, FString& OutError) const override;
	virtual bool CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
		const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const override;
	virtual bool PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError) override;
	virtual bool ValidatePreparedSaveData(FString& OutError) const override;
	virtual void ApplyPreparedSaveData() override;
	virtual void DiscardPreparedSaveData() override;

	void HandleItemAcquired(FGameplayTag Channel, const FTerItemAcquiredMessage& Message);
	void HandleRestPointActivated(FGameplayTag Channel, const FTerRestPointActivatedMessage& Message);
	void HandleRestMenuActivated();

	UFUNCTION()
	void HandlePlayerEndPlay(AActor* Actor, EEndPlayReason::Type Reason);

	ATerPlayerController* GetLocalAuthorityPlayer() const;
	void QueueTutorial(ETerTutorialTrigger Trigger);
	bool StartQueuedTutorial(float DeltaTime, uint64 QueuedFrame, FGuid RunId);
	void StartTutorial(FGuid RunId);
	void ContinueTutorial(FGuid RunId);
	bool TryOpenTutorialScreen(ATerPlayerController& Player, FGameplayTag Screen, FText& OutBlockedReason) const;
	void ContinueAfterOpeningScreen(FGuid RunId);
	void FinishTutorial(FGuid RunId);
	bool BeginInventoryEntry(ATerPlayerController& Player);
	void HandleInventoryEntryTimeout();
	void ClearInventoryEntry();

	void ShowTutorialPopup(FGuid RunId, ATerPlayerController& Player);
	void HandlePopupAcknowledged(FGameplayTag Channel, const FTerPopupResponseMessage& Message);
	void HandlePopupClosed(FGameplayTag Channel, const FTerPopupResponseMessage& Message);
	bool MatchesTutorialPopup(const FTerPopupResponseMessage& Message) const;
	void ClearTutorialPopup(FGuid RunId, bool bHide);

	bool StartGuide(FGuid RunId, FName GuideId, FGameplayTag OpenedScreen, FTerUIGuideFinished OnFinished);
	void ActivateGuide(FGuid RunId);
	void AdvanceGuide();
	void ClearPendingGuideActivation();
	void CancelGuide();
	void FinishGuide(bool bNotifyFinished = true);
	void BroadcastGuideChanged(FName GuideId, int32 StepIndex, bool bEnded) const;

	UPROPERTY(EditDefaultsOnly, Category="Tutorial", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerTutorialRow"))
	TObjectPtr<UDataTable> TutorialTable;

	UPROPERTY(EditDefaultsOnly, Category="UI Guide", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerUIGuideRow"))
	TObjectPtr<UDataTable> GuideTable;

	TWeakObjectPtr<ATerPlayerController> PlayerController;
	FDelegateHandle RestMenuActivatedHandle;
	FGameplayMessageListenerHandle ItemAcquiredListener;
	FGameplayMessageListenerHandle RestPointActivatedListener;
	FGameplayMessageListenerHandle PopupAckListener;
	FGameplayMessageListenerHandle PopupClosedListener;

	TArray<FName> CompletedTutorials;
	TOptional<FTerTutorialSaveData> PreparedSaveData;

	FTSTicker::FDelegateHandle StartTicker;
	FTimerHandle StartDelayTimer;
	FName ActiveTutorialId;
	FGuid ActiveTutorialRunId;
	FTerTutorialRow ActiveTutorialRow;
	bool bWaitingForInventoryEntry = false;
	TWeakObjectPtr<UTerInventoryScreen> InventoryEntryScreen;
	TWeakObjectPtr<ULocalPlayer> InventoryEntryInputPlayer;
	FTimerHandle InventoryEntryTimeout;

	FGuid PopupRequestId;
	bool bDispatchingPopup = false;
	bool bPopupAcknowledged = false;
	bool bPopupClosedDuringDispatch = false;

	FGuid GuideRunId;
	FName ActiveGuideId;
	FGameplayTag ActiveGuideScreen;

	UPROPERTY(Transient)
	FTerUIGuideRow ActiveGuideRow;

	int32 GuideStepIndex = INDEX_NONE;
	TWeakObjectPtr<UTerUIActivatableWidget> PendingGuideScreen;
	FDelegateHandle PendingGuideActivationHandle;
	TWeakObjectPtr<UTerUIActivatableWidget> GuideTextWidget;
	TSharedPtr<IInputProcessor> GuideInputProcessor;
	FTerUIGuideFinished GuideFinished;
	bool bGuideEndingPlay = false;
};
