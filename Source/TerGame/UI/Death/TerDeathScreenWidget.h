#pragma once

#include "UI/TerUIActivatableWidget.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Containers/Ticker.h"
#include "TerDeathScreenWidget.generated.h"

class UTerKeyHintWidget;
class UMaterialInterface;
class UWidgetAnimation;
class UVerticalBox;
class UCommonTextBlock;
class UCommonTextStyle;
class UTerRebootWidget;
class UImage;
class UMaterialInstanceDynamic;
struct FTerRespawnInputReadyMessage;

/** Menu-layer death presentation. Gameplay input remains owned by the controller. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerDeathScreenWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()
public:
	UTerDeathScreenWidget(const FObjectInitializer& ObjectInitializer);
	/** The WBP calls this after its configurable error-message sequence has finished. */
	UFUNCTION(BlueprintCallable, Category="Ter|Death")
	void NotifyDeathIntroFinished();
	void BeginExit();

	/** Resident UI-domain materials. PC drives Progress: 0=world visible, 1=fully covered. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Transition")
	TObjectPtr<UMaterialInterface> TVOffMaterial;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Transition")
	TObjectPtr<UMaterialInterface> RebootMaterial;
	/** Resident widget class; its Designer owns reboot log layout and presentation. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Transition")
	TSubclassOf<UTerRebootWidget> RebootWidgetClass;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Transition")
	FLinearColor TransitionColor = FLinearColor::Black;
	/** Presentation durations are divided by this speed; gameplay delays are unaffected. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Transition", meta=(ClampMin="0.25", ClampMax="4.0"))
	float EffectSpeed = 1.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Transition", meta=(ClampMin="0.1", ClampMax="5.0", Units="s"))
	float TVOffDuration = 0.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Background")
	FLinearColor DimColor = FLinearColor::Black;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Background", meta=(ClampMin="0", ClampMax="1"))
	float DimOpacity = 0.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Background", meta=(ClampMin="0.1", ClampMax="5.0", Units="s"))
	float DimDuration = 0.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Background", meta=(ClampMin="0.1", ClampMax="5.0", Units="s"))
	float DeathGlitchDuration = 0.5f;
	/** Local retainer effect; also used for boot logs by the existing PC cover. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Logs")
	TObjectPtr<UMaterialInterface> TerminalEffectMaterial;
	/** 0=ordered, 1=random. The reboot material exposes TileOrder and GridSize. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Transition", meta=(ClampMin="0", ClampMax="1"))
	float TileOrder = 1.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Transition", meta=(ClampMin="1"))
	float TileGridSize = 24.0f;
	/** Presentation only; gameplay still owns the respawn input delay. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Logs", meta=(ClampMin="0.1", ClampMax="5.0", Units="s"))
	float IntroDuration = 2.0f;
	/** Additional seconds after the background reaches its target opacity, before text starts. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Logs", meta=(ClampMin="0.0", Units="s"))
	float IntroStartDelay = 0.0f;
	/** Seconds from activation; independent of the intro. Input readiness still gates visibility. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Hint", meta=(ClampMin="0.0", Units="s"))
	float HintDelay = 2.0f;
	/** Bounded to leave headroom in the existing player-transition watchdog. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Transition", meta=(ClampMin="0.1", ClampMax="5.0", Units="s"))
	float RebootDuration = 2.0f;
	/** Font settings for generated death/boot logs come only from this CommonTextStyle. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Logs")
	TSubclassOf<UCommonTextStyle> LogTextStyle;
	/** All title font settings, including size, come from this CommonTextStyle. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Logs")
	TSubclassOf<UCommonTextStyle> ErrorTitleTextStyle;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Logs")
	FLinearColor ErrorLogColor = FLinearColor(0.65f, 0.85f, 0.95f, 0.58f);
	UPROPERTY(meta=(DeprecatedProperty, DeprecationMessage="Edit WBP_Reboot LogColor instead."))
	FLinearColor RebootLogColor = FLinearColor(0.55f, 0.9f, 0.95f, 0.58f);
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Logs", meta=(MultiLine="true"))
	TArray<FText> LeftErrorLines;
	/** Array order is the reveal order, starting at the bottom-right. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Death|Logs", meta=(MultiLine="true"))
	TArray<FText> RightErrorLines;
	UPROPERTY(meta=(DeprecatedProperty, DeprecationMessage="Edit WBP_Reboot LeftLines instead."))
	TArray<FText> RebootLeftLines;
	UPROPERTY(meta=(DeprecatedProperty, DeprecationMessage="Edit WBP_Reboot RightLines instead."))
	TArray<FText> RebootRightLines;
protected:
	virtual void NativePreConstruct() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual void NativeDestruct() override;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UTerKeyHintWidget> RespawnKeyHint;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> LeftErrorLog;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> RightErrorLog;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UImage> DeathDim;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UImage> DeathBackground;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> ErrorTitle;
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Death")
	void ReceiveDeathStarted();
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Death")
	void ReceiveRespawnHintChanged(bool bVisible);
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Death")
	void ReceiveDeathExit();
private:
	void HandleInputReady(FGameplayTag Channel, const FTerRespawnInputReadyMessage& Message);
	void RefreshHint();
	void StartHintDelay();
	bool HandleHintDelayElapsed(float DeltaTime);
	void BuildErrorLogs();
	void HideIntroText();
	void ScheduleDeathIntro();
	bool HandleIntroDelayElapsed(float DeltaTime);
	void StartErrorLogs();
	bool RevealNextErrorRows(float DeltaTime);
	void StopErrorLogs(bool bShowAll);
	void StartDeathEffects();
	bool TickDeathEffects(float DeltaTime);
	void StopDeathEffects();
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DeathGlitchMID;
	FTSTicker::FDelegateHandle DeathEffectTicker;
	double DeathEffectStartedAt = 0.0;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UCommonTextBlock>> LeftRows;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UCommonTextBlock>> RightRows;
	FTSTicker::FDelegateHandle ErrorLogTicker;
	FTSTicker::FDelegateHandle IntroDelayTicker;
	FTSTicker::FDelegateHandle HintDelayTicker;
	int32 NextLogRow = 0;
	FGameplayMessageListenerHandle InputReadyListener;
	bool bInputReady = false;
	bool bIntroFinished = false;
	bool bIntroStarted = false;
	bool bBackgroundComplete = false;
	bool bHintVisible = false;
	bool bHintDelayElapsed = false;
	bool bExiting = false;
};
