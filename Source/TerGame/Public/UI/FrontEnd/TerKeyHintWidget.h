#pragma once

#include "CoreMinimal.h"
#include "CommonInputTypeEnum.h"
#include "CommonUserWidget.h"
#include "TerKeyHintWidget.generated.h"

class UImage;
class UCommonTextBlock;
class UCommonTextStyle;
class UTexture2D;
class ULocalPlayer;

/** Logical UI input whose glyph changes with the active input device. */
UENUM(BlueprintType)
enum class ETerUIKeyHint : uint8
{
	Back,
	Confirm,
	Reset,
	ResetAll,
	TabPrevious,
	TabNext,
	Respawn
};

namespace TerUIKeyIcons
{
	/** Foundation Controller_Icon texture for the hint on the given device. */
	TERGAME_API FSoftObjectPath ResolveIconPath(ETerUIKeyHint Hint, ECommonInputType InputType, const FString& GamepadName);
	/** Every icon path required by keyboard and the supported gamepad families. */
	TERGAME_API void GetPreloadPaths(TArray<FSoftObjectPath>& OutPaths);
	/** Finds an icon that the active UI Client bundle has already loaded. Never loads synchronously. */
	TERGAME_API UTexture2D* FindLoadedIcon(ETerUIKeyHint Hint, ECommonInputType InputType, const FString& GamepadName);
	TERGAME_API bool IsPlayStationGamepad(const FString& GamepadName);
	TERGAME_API bool IsNintendoGamepad(const FString& GamepadName);
	/** Current input type and gamepad name of a local player (Mouse & Keyboard when unknown). */
	TERGAME_API ECommonInputType GetInputType(const ULocalPlayer* LocalPlayer, FString* OutGamepadName = nullptr);
}

/**
 * Key glyph + label used for footer and navigation hints.
 * Builds its own Image/CommonTextBlock when the Widget Blueprint has no designer tree.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerKeyHintWidget : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	UTerKeyHintWidget(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category="Ter|KeyHint")
	void SetLabel(const FText& InLabel);

	UFUNCTION(BlueprintCallable, Category="Ter|KeyHint")
	void SetHint(ETerUIKeyHint InHint);

	UFUNCTION(BlueprintCallable, Category="Ter|KeyHint")
	void RefreshIcon();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint")
	ETerUIKeyHint Hint = ETerUIKeyHint::Back;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint")
	FText Label;

	UPROPERTY(EditAnywhere, Category="Ter|KeyHint")
	FVector2D IconSize = FVector2D(36.f, 36.f);

	/** Label font settings come only from this CommonTextStyle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|KeyHint")
	TSubclassOf<UCommonTextStyle> LabelTextStyle;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UImage> KeyIcon;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UCommonTextBlock> KeyLabel;

private:
	void HandleInputMethodChanged(ECommonInputType NewInputType);
	void ApplyIcon(ECommonInputType InputType, const FString& GamepadName);
};
