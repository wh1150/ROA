#pragma once

#include "CoreMinimal.h"
#include "Dialogue/TerDialogueRunner.h"
#include "TerDialoguePresentationController.generated.h"

class UAudioComponent;
class USoundBase;

UENUM(BlueprintType)
enum class ETerDialoguePresentationPhase : uint8
{
	None,
	Line,
	Choices
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialoguePresentationOptions
{
	GENERATED_BODY()
	/** Zero displays immediately. Timed and RichText lines always display immediately. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue", meta=(ClampMin="0", ClampMax="10000"))
	float GraphemesPerSecond = 30.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue")
	bool bPlayVoice = true;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDialoguePresentationState
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	ETerDialoguePresentationPhase Phase = ETerDialoguePresentationPhase::None;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FGuid PresentationId;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FTerDialogueLineViewData Line;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FTerDialogueChoiceSetViewData Choices;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	FText VisibleText;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	int32 RevealedGraphemes = 0;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	int32 TotalGraphemes = 0;
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	bool bTextFullyRevealed = false;
	/** True only when a manual line is fully displayed. A first click can reveal it earlier. */
	UPROPERTY(BlueprintReadOnly, Category="Dialogue")
	bool bCanAdvance = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerDialoguePresentationChanged, const FTerDialoguePresentationState&, Presentation);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTerDialogueVoiceFailed, FGuid, PresentationId, FText, Error);

/** Owns UI presentation, not flow or timed-line deadlines. Retain this object in a UPROPERTY/BP variable. */
UCLASS(BlueprintType)
class TERGAME_API UTerDialoguePresentationController : public UObject
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Presentation", meta=(WorldContext="WorldContextObject"))
	static UTerDialoguePresentationController* CreatePresentationController(UObject* WorldContextObject);

	/** Binds to an existing runner, including an already visible line or choice. Does not start it. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Presentation")
	bool BindRunner(UTerDialogueRunner* InRunner, const FTerDialoguePresentationOptions& InOptions, FText& OutError);
	/** Unbind and cancel typing/audio; does not stop the runner. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Presentation")
	void Detach();
	UFUNCTION(BlueprintPure, Category="Ter|Dialogue|Presentation")
	const FTerDialoguePresentationState& GetPresentation() const { return Presentation; }
	UFUNCTION(BlueprintPure, Category="Ter|Dialogue|Presentation")
	UTerDialogueRunner* GetRunner() const { return Runner; }
	/** First click reveals a manual line, second advances. Timed lines reject clicks. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Presentation")
	bool RequestAdvance(FGuid ExpectedPresentationId);
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Presentation")
	bool ChooseChoice(FGuid ExpectedPresentationId, FName ChoiceId);
	UPROPERTY(BlueprintAssignable, Category="Ter|Dialogue|Presentation")
	FTerDialoguePresentationChanged OnPresentationChanged;
	/** Optional voice failure does not fail or delay Dialogue flow. */
	UPROPERTY(BlueprintAssignable, Category="Ter|Dialogue|Presentation")
	FTerDialogueVoiceFailed OnVoiceFailed;
	virtual UWorld* GetWorld() const override;
	virtual void BeginDestroy() override;

private:
	UFUNCTION()
	void HandleLine(const FTerDialogueLineViewData& Line);
	UFUNCTION()
	void HandleChoices(const FTerDialogueChoiceSetViewData& Choices);
	UFUNCTION()
	void HandleInvalidated(FGuid PresentationId);
	void UnbindRunner();
	void ResetPresentation(bool bNotify);
	void NotifyChanged();
	bool IsCurrent(FGuid Id) const;
	void UpdateTyping(FGuid Id);
	void RevealAll(FGuid Id);
	void LoadVoice(uint64 ExpectedGeneration, FGuid Id);
	void HandleVoiceLoaded(uint64 ExpectedGeneration, FGuid Id);
	void ReportVoiceFailure(FGuid Id);

	UPROPERTY(Transient)
	TObjectPtr<UTerDialogueRunner> Runner;
	UPROPERTY(Transient)
	FTerDialoguePresentationState Presentation;
	UPROPERTY(Transient)
	FTerDialogueLineViewData LastLine;
	uint64 LastLineSessionGeneration = 0;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> VoiceComponent;
	FTerDialoguePresentationOptions Options;
	TArray<int32> CharacterEnds;
	FString PlainText;
	FTimerHandle TypingTimer;
	FTimerHandle RevealTimer;
	TSharedPtr<FStreamableHandle> VoiceLoad;
	uint64 Generation = 0;
};
