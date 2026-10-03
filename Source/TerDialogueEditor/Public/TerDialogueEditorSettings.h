#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TerDialogueEditorSettings.generated.h"

UCLASS(Config=Editor, DefaultConfig, meta=(DisplayName="Ter Dialogue Authoring"))
class TERDIALOGUEEDITOR_API UTerDialogueEditorSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Project-relative RuleSet path. The file contents remain the authoring authority. */
	UPROPERTY(Config, EditAnywhere, Category="Compiler", meta=(FilePathFilter="json"))
	FFilePath RuleSetFile = { TEXT("Config/Dialogue/DialogueRules.json") };
};
