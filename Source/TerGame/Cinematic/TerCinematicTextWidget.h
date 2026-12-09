#pragma once

#include "Blueprint/UserWidget.h"
#include "Containers/Ticker.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "NKMTextRef.h"
#include "TerCinematicTextWidget.generated.h"

class UWidget;
class UTerKeyHintWidget;
struct FTerCinematicSkipState;

/** Message sent on Ter.Message.Cinematic.Text: show / hide one named widget of the cinematic text WBP. */
USTRUCT(BlueprintType)
struct FTerCinematicTextMessage
{
	GENERATED_BODY()

	/** Name of the widget in the WBP (e.g. Names1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Text")
	FName Target;

	/** Set on show when the target is a TextBlock. Empty keeps the current text. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Text", meta=(MultiLine=true))
	FText Text;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Text")
	bool bVisible = true;

	/** Fade time in seconds (ease out). 0 = immediate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Text", meta=(ClampMin="0"))
	float Duration = 1.f;
};

/**
 * Base for the cinematic text WBP (attached through the Ter.UI.Extension.Cinematic extension point).
 * Listens for FTerCinematicTextMessage and fades the named child widget in / out with an ease-out curve over Duration.
 * Layout and extra animation live in the WBP (OnCinematicText is called for every message it handles).
 */
UCLASS(Abstract)
class TERGAME_API UTerCinematicTextWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * Show / hide a widget of the cinematic text WBP.
	 * Text is a String Table entry ("Ter.Cinematic::Key", source in Localization/Source/Cinematic.json) so it is localized; unset keeps the current text.
	 * In the editor world (Sequencer playback, events need Call In Editor) it drives an editor-only preview of the WBP on the level viewport.
	 */
	UFUNCTION(BlueprintCallable, Category="Cinematic Text", meta=(WorldContext="WorldContextObject"))
	static void BroadcastCinematicText(const UObject* WorldContextObject, FName Target, FNKMTextRef Text, bool bVisible = true, float Duration = 1.f);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** Called after the target's text and fade are set up. */
	UFUNCTION(BlueprintImplementableEvent, Category="Cinematic Text")
	void OnCinematicText(UWidget* TargetWidget, const FTerCinematicTextMessage& Message);

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTerKeyHintWidget> SkipKeyHint;

private:
	struct FFade
	{
		TWeakObjectPtr<UWidget> Widget;
		float From = 0.f;
		float To = 0.f;
		float Duration = 0.f;
		float Elapsed = 0.f;
	};

	void HandleMessage(FGameplayTag Channel, const FTerCinematicTextMessage& Message);
	/** A skipped sequence never reaches its hide events: hide every shown target when the player's cinematic ends. */
	void HandleCinematicState(FGameplayTag Channel, const FTerCinematicSkipState& State);
	bool TickFades(float DeltaTime);
	static void ApplyOpacity(UWidget* Widget, float Opacity);

	UPROPERTY(Transient)
	TObjectPtr<UTerKeyHintWidget> ActiveSkipHint;

	FGameplayMessageListenerHandle Listener;
	FGameplayMessageListenerHandle CinematicListener;
	FTSTicker::FDelegateHandle FadeTicker;
	TArray<FFade> Fades;
	/** Targets shown by a message since the last hide-all. */
	TArray<TWeakObjectPtr<UWidget>> ShownTargets;
	bool bCinematicActive = false;
};
