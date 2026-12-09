#pragma once

#include "Components/RichTextBlockDecorator.h"
#include "CoreMinimal.h"
#include "TerKeyHintRichTextDecorator.generated.h"

class UInputAction;
class UTerKeyHintWidget;

/**
 * Rich text decorator for <key id="Guard"/>: puts a key hint widget showing the current binding of the mapped
 * InputAction into the text line. Axis actions (<key id="Move"/>) show every bound key (W A S D) or one stick icon.
 * Unknown ids show "[id]". Make a Blueprint subclass, fill Actions, and add it to
 * the rich text block's decorator classes.
 */
UCLASS(Blueprintable, Config=Game)
class TERGAME_API UTerKeyHintRichTextDecorator : public URichTextBlockDecorator
{
	GENERATED_BODY()

public:
	UTerKeyHintRichTextDecorator(const FObjectInitializer& ObjectInitializer);

	virtual TSharedPtr<ITextDecorator> CreateDecorator(URichTextBlock* InOwner) override;

	/** Key widget placed in the line (for example WBP_KeyHint). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint")
	TSubclassOf<UTerKeyHintWidget> KeyHintClass;

	/** Markup id → input whose bound key is shown. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint")
	TMap<FName, TObjectPtr<UInputAction>> Actions;

	UPROPERTY(Config, EditDefaultsOnly, Category="Ter|KeyHint")
	TSoftClassPtr<UTerKeyHintWidget> SkillKeyHintClass;

	UPROPERTY(Config, EditDefaultsOnly, Category="Ter|KeyHint")
	FName SkillRepeatTextWidget;

	/**
	 * Axis actions (anything but Boolean, e.g. movement) show up to this many bound keys side by side in mapping
	 * order (W A S D); a gamepad shows its single stick. Order the keys in the Input Mapping Context.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint", meta=(ClampMin="1", ClampMax="8"))
	int32 MaxKeysPerAction = 4;

	/** Gap between the keys of one multi-key action. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint", meta=(ClampMin="0"))
	float KeySpacing = 2.f;
};
