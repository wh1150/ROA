#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DeveloperSettings.h"
#include "Layout/Margin.h"
#include "TerUIStyleSettings.generated.h"

class UCommonTextStyle;
class UMaterialInterface;
class UMaterialParameterCollection;
class UTerUIButtonSkin;
class UTerUIPanelFrame;
class UTerUIRowSkin;

/**
 * One visual role of a skin (category tab, option row, action button, main panel, sub group...).
 * A role is data, not a subclass: every screen reuses the same skin widgets and picks a style asset.
 */
UCLASS(BlueprintType)
class TERUI_API UTerUISkinStyle : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Instance of M_UI_SDF_Box (or another skin material) drawn behind the content. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Style")
	TObjectPtr<UMaterialInterface> BaseMaterial;

	/** Padding between the skin edge and its content. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Style")
	FMargin ContentPadding = FMargin(24.f, 12.f);

	/** Existing CommonTextStyle for the skin's own label. Its color is replaced by the palette inversion. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Style")
	TSubclassOf<UCommonTextStyle> TextStyle;

	/** Left accent bar that marks the selected/highlighted entry. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Style")
	bool bShowFocusIndicator = true;

	/** Content (text and glyph tint) inverts to the surface color while highlighted. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Style")
	bool bInvertContentOnHighlight = true;
};

/** Project Settings > Ter UI Style: the palette and the shared skin classes/styles code-built UI uses. */
UCLASS(Config=Game, defaultconfig, meta=(DisplayName="Ter UI Style"))
class TERUI_API UTerUIStyleSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** MPC_UI_Global. Materials read it directly; code reads its default values. */
	UPROPERTY(Config, EditAnywhere, Category="Palette")
	TSoftObjectPtr<UMaterialParameterCollection> Palette;

	UPROPERTY(Config, EditAnywhere, Category="Components")
	TSoftClassPtr<UTerUIButtonSkin> ButtonSkinClass;

	UPROPERTY(Config, EditAnywhere, Category="Components")
	TSoftClassPtr<UTerUIRowSkin> RowSkinClass;

	UPROPERTY(Config, EditAnywhere, Category="Components")
	TSoftClassPtr<UTerUIPanelFrame> PanelFrameClass;

	UPROPERTY(Config, EditAnywhere, Category="Styles")
	TSoftObjectPtr<UTerUISkinStyle> CategoryTabStyle;

	UPROPERTY(Config, EditAnywhere, Category="Styles")
	TSoftObjectPtr<UTerUISkinStyle> OptionRowStyle;

	UPROPERTY(Config, EditAnywhere, Category="Styles")
	TSoftObjectPtr<UTerUISkinStyle> ActionStyle;

	UPROPERTY(Config, EditAnywhere, Category="Styles")
	TSoftObjectPtr<UTerUISkinStyle> PanelMainStyle;

	UPROPERTY(Config, EditAnywhere, Category="Styles")
	TSoftObjectPtr<UTerUISkinStyle> PanelSubGroupStyle;

	static const UTerUIStyleSettings& Get() { return *GetDefault<UTerUIStyleSettings>(); }
};
