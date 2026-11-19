#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DeveloperSettings.h"
#include "Layout/Margin.h"
#include "TerUIStyleSettings.generated.h"

class UCommonTextStyle;
class UMaterialInterface;
class UMaterialParameterCollection;
class USoundBase;
class USoundClass;
class UTerUIButtonSkin;
class UTerUIPanelFrame;
class UTerUIRowSkin;
class UUserWidget;
class UWorld;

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

	/** Played when the skin highlights (hover or focus). None = silent. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	TObjectPtr<USoundBase> HighlightSound;

	/** Played when the button around a button skin is clicked. None = silent. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sound")
	TObjectPtr<USoundBase> ClickSound;
};

/** Project Settings > Ter UI Style: the palette and the shared skin classes/styles code-built UI uses. */
UCLASS(Config=Game, defaultconfig, meta=(DisplayName="Ter UI Style"))
class TERUI_API UTerUIStyleSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category="Components", meta=(ToolTip="OptionButton(TerSettingsPopupOption)과 OptionSkin을 포함하는 옵션 팝업 엔트리 WBP입니다."))
	TSoftClassPtr<UUserWidget> OptionPopupEntryClass;

	// --- 공통 기본 에셋은 UI 활성화의 비동기 프리로드에 포함한다. -----------------------------
	UPROPERTY(Config, EditAnywhere, Category="Defaults", meta=(ToolTip="슬라이더가 별도 머티리얼을 지정하지 않았을 때 사용하는 게이지입니다."))
	TSoftObjectPtr<UMaterialInterface> DefaultGaugeMaterial;

	UPROPERTY(Config, EditAnywhere, Category="Defaults", meta=(ToolTip="타겟 정보가 별도 지정하지 않았을 때 사용하는 연결선입니다."))
	TSoftObjectPtr<UMaterialInterface> DefaultTargetLeaderMaterial;

	UPROPERTY(Config, EditAnywhere, Category="Defaults", meta=(ToolTip="로딩 화면의 기본 표시 머티리얼입니다."))
	TSoftObjectPtr<UMaterialInterface> DefaultLoadingIndicatorMaterial;

	UPROPERTY(Config, EditAnywhere, Category="Navigation", meta=(ToolTip="로딩 실패 화면에서 돌아갈 메인 메뉴 맵입니다. 이동할 때 엔진이 로드합니다."))
	TSoftObjectPtr<UWorld> MainMenuMap;

	/** MPC_UI_Global. Materials read it directly; code reads its default values. */
	UPROPERTY(Config, EditAnywhere, Category="Palette")
	TSoftObjectPtr<UMaterialParameterCollection> Palette;

	UPROPERTY(Config, EditAnywhere, Category="Components")
	TSoftClassPtr<UTerUIButtonSkin> ButtonSkinClass;

	UPROPERTY(Config, EditAnywhere, Category="Components")
	TSoftClassPtr<UTerUIRowSkin> RowSkinClass;

	UPROPERTY(Config, EditAnywhere, Category="Components")
	TSoftClassPtr<UTerUIPanelFrame> PanelFrameClass;

	/** Sound class the skins' HighlightSound/ClickSound play in (e.g. the effects class the volume option controls). None = the sound's own class. */
	UPROPERTY(Config, EditAnywhere, Category="Sound")
	TSoftObjectPtr<USoundClass> UISoundClass;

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

	/** Default body text style used by code-built dialogue choices. */
	UPROPERTY(Config, EditAnywhere, Category="Text Styles")
	TSoftClassPtr<UCommonTextStyle> BodyTextStyle;

	/** Compact body text style used by loading/debug reason text. */
	UPROPERTY(Config, EditAnywhere, Category="Text Styles")
	TSoftClassPtr<UCommonTextStyle> BodySmallTextStyle;

	/** Assets that must be resident before code-built UI starts resolving shared styles. */
	void GetPreloadPaths(TArray<FSoftObjectPath>& OutPaths) const;

	static const UTerUIStyleSettings& Get() { return *GetDefault<UTerUIStyleSettings>(); }
};
