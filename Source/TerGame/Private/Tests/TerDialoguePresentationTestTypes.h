#pragma once

#include "Dialogue/TerDialoguePresentationController.h"
#include "UI/Dialogue/TerDialoguePresentationWidget.h"
#include "TerDialoguePresentationTestTypes.generated.h"

UCLASS(NotBlueprintable, HideDropdown)
class UTerDialoguePresentationTestEvents : public UObject
{
	GENERATED_BODY()
public:
	UPROPERTY()
	TObjectPtr<UTerDialogueRunner> Runner;
	UPROPERTY()
	TObjectPtr<UTerDialogueContext> Context;
	UPROPERTY()
	TObjectPtr<UTerDialogueScriptDataAsset> RestartScript;
	int32 Changes = 0;
	int32 VoiceFailures = 0;
	FText LastError;
	bool bStopOnLine = false;
	bool bRestartOnClear = false;
	bool bRestarted = false;
	UFUNCTION()
	void Changed(const FTerDialoguePresentationState& Data)
	{
		++Changes;
		if (bStopOnLine && Data.Phase == ETerDialoguePresentationPhase::Line) { Runner->StopDialogue(); }
		if (bRestartOnClear && !bRestarted && Data.Phase == ETerDialoguePresentationPhase::None)
		{ bRestarted = true; Runner->StartDialogue(RestartScript, Context); }
	}
	UFUNCTION()
	void VoiceFailed(FGuid Id, FText Error) { ++VoiceFailures; }
	UFUNCTION()
	void Failed(FText Error) { LastError = Error; }
};

UCLASS(NotBlueprintable, HideDropdown)
class UTerDialoguePresentationTestWidget : public UTerDialoguePresentationWidget
{
	GENERATED_BODY()
public:
	void ConstructForTest() { NativeConstruct(); }
	void DestructForTest() { NativeDestruct(); }
	ETerDialoguePresentationPhase LastPhase = ETerDialoguePresentationPhase::None;
	virtual void ReceivePresentationChanged_Implementation(const FTerDialoguePresentationState& Data) override { LastPhase = Data.Phase; }
};
