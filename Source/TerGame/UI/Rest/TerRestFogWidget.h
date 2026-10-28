#pragma once

#include "UI/TerUIUserWidget.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Interaction/TerRestTypes.h"
#include "TerRestFogWidget.generated.h"

class UImage;
class UWidgetAnimation;

/** Player-filtered HUD.Full presentation; the rest ability retains gameplay ownership. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerRestFogWidget : public UTerUIUserWidget
{
	GENERATED_BODY()
public:
	UTerRestFogWidget(const FObjectInitializer& ObjectInitializer);
	/** Keep the Rest action's cover/reveal timeouts above these durations. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Rest|Fog", meta=(ClampMin="0.1", ClampMax="5.0", Units="s"))
	float CoverDuration = 0.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Rest|Fog", meta=(ClampMin="0.1", ClampMax="5.0", Units="s"))
	float RevealDuration = 0.5f;
protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
	TObjectPtr<UImage> FogImage;
	UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetAnim))
	TObjectPtr<UWidgetAnimation> FogCover;
	UPROPERTY(Transient, BlueprintReadOnly, meta=(BindWidgetAnim))
	TObjectPtr<UWidgetAnimation> FogReveal;
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Rest|Fog")
	void ReceiveCover();
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Rest|Fog")
	void ReceiveSetCovered();
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Rest|Fog")
	void ReceiveReveal();
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Rest|Fog")
	void ReceiveClear();
private:
	void HandlePresentation(FGameplayTag Channel, const FTerRestPresentationMessage& Message);
	void StopVisuals();
	void ClearVisuals();
	UFUNCTION()
	void HandleCoverFinished();
	UFUNCTION()
	void HandleRevealFinished();
	FGameplayMessageListenerHandle PresentationListener;
	TWeakObjectPtr<UTerGameplayAbility_Rest> ActiveSession;
	enum class EPlayback : uint8 { None, Cover, Covered, Reveal };
	EPlayback Playback = EPlayback::None;
};
