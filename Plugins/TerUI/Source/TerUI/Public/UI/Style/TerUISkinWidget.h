#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIUserWidget.h"
#include "TerUISkinWidget.generated.h"

class UButton;
class UCommonTextBlock;
class UImage;
class UMaterialInstanceDynamic;
class UNamedSlot;
class USoundBase;
class UTerUISkinStyle;
class UTextBlock;
class UWidgetAnimation;

/**
 * Base of the reusable skins (WBP_Button_Base, WBP_Option_Row_Container).
 *
 * A skin only draws: the logic stays on the widgets it wraps. Mouse hover and gamepad/keyboard focus both end in
 * UpdateHighlightState(bool), which plays Anim_Highlight forward or backward. The animation keys HighlightAlpha and
 * BracketOffset (edit timing and easing in the WBP Animation panel); their setters push the values to the
 * Img_SDF_Base material (M_UI_SDF_Box: HoverProgress, BracketOffset) and invert the content colors.
 * Anim_Boot is the stepped "system boot" flicker a panel frame plays when it opens.
 */
UCLASS(Abstract, Blueprintable)
class TERUI_API UTerUISkinWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	UTerUISkinWidget(const FObjectInitializer& ObjectInitializer);

	/** Visual role (material preset, padding, text style). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Skin")
	TObjectPtr<UTerUISkinStyle> Style;

	/** 0 idle .. 1 highlighted. Keyed by Anim_Highlight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetHighlightAlpha, Interp, Category="Ter|Skin")
	float HighlightAlpha = 0.f;

	/** Corner bracket distance outside the box in px; Anim_Highlight snaps it from 6 to 0 (lock-on). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetBracketOffset, Interp, Category="Ter|Skin")
	float BracketOffset = 6.f;

	UFUNCTION(BlueprintSetter)
	void SetHighlightAlpha(float InAlpha);

	UFUNCTION(BlueprintSetter)
	void SetBracketOffset(float InOffset);

	UFUNCTION(BlueprintCallable, Category="Ter|Skin")
	void SetStyle(UTerUISkinStyle* InStyle);

	/** Inversion of the row this skin sits on (set by the row). */
	void SetParentInversion(float InInversion);

	/** Marks the skin as the current choice (selected category, active tab) without focus. */
	UFUNCTION(BlueprintCallable, Category="Ter|Skin")
	void SetSelected(bool bInSelected);

	/** Warning look (Color_Accent_Warn), e.g. duplicate or unassigned key bindings. */
	UFUNCTION(BlueprintCallable, Category="Ter|Skin")
	void SetWarning(bool bInWarning);

	/** Hides the skin until PlayBoot (used by a panel frame for its staggered intro). */
	UFUNCTION(BlueprintCallable, Category="Ter|Skin")
	void PrepareBoot();

	/** Plays Anim_Boot (stepped flicker into view). */
	UFUNCTION(BlueprintCallable, Category="Ter|Skin")
	void PlayBoot();

	UFUNCTION(BlueprintPure, Category="Ter|Skin")
	bool IsHighlighted() const { return bHighlighted; }

protected:
	/** Single entry point for hover and focus. Default plays Anim_Highlight forward/backward; override in BP to add more. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|Skin")
	void UpdateHighlightState(bool bIsHighlighted);

	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;
	virtual void NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& Event) override;
	UFUNCTION()
	void RequestHighlightRefresh();
	void HandleSlateFocusChanging(const FFocusEvent& Event, const FWeakWidgetPath& OldPath, const TSharedPtr<SWidget>& OldWidget, const FWidgetPath& NewPath, const TSharedPtr<SWidget>& NewWidget);
	bool bHighlightRefreshPending = true;

	/** Whether the wrapped widget is hovered or focused. */
	virtual bool ComputeHighlight() const { return false; }
	virtual bool IsHighlightInputEnabled() const { return GetIsEnabled(); }
	bool bLastHighlightInputEnabled = true;
	/** Applies style padding/text style. */
	virtual void ApplyStyle();
	/** Pushes material parameters and content colors for the current state. */
	virtual void ApplyVisuals();
	/** Inversion of this skin's content: own highlight combined with the parent row's. */
	float GetContentInversion() const;
	/** Plays one of the style's UI sounds (nothing when unset). */
	void PlayStyleSound(USoundBase* Sound) const;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Skin", meta=(BindWidgetOptional))
	TObjectPtr<UImage> Img_SDF_Base;

	/** Accent bar / bracket shown for highlight and selection. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|Skin", meta=(BindWidgetOptional))
	TObjectPtr<UImage> Img_FocusIndicator;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Ter|Skin", meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Anim_Highlight;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Ter|Skin", meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Anim_Boot;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BaseMaterial;

	float ParentInversion = 0.f;
	bool bHighlighted = false;
	bool bSelected = false;
	bool bWarning = false;

private:
	void EnsureMaterial();
	void SyncMaterialState();
	void SetMaterialScalar(FName Name, float Value, TOptional<float>& AppliedValue);
	FVector2D AppliedSize = FVector2D::ZeroVector;
	TOptional<float> AppliedHighlight;
	TOptional<float> AppliedBracketOffset;
	TOptional<float> AppliedInversion;
	TOptional<float> AppliedSelection;
	TOptional<float> AppliedWarning;
};

/**
 * WBP_Button_Base: placed as the content of a UButton (or created by code with Wrap). The button keeps its click,
 * focus and navigation logic; its own brushes are cleared and the skin draws instead. Custom content
 * (icons, key hints, several texts) goes in Slot_CustomContent; otherwise Txt_DefaultLabel shows LabelText.
 */
UCLASS(Abstract, Blueprintable)
class TERUI_API UTerUIButtonSkin : public UTerUISkinWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Skin")
	FText LabelText;

	UFUNCTION(BlueprintCallable, Category="Ter|Skin")
	void SetLabelText(const FText& InText);

	UFUNCTION(BlueprintPure, Category="Ter|Skin")
	FText GetLabelText() const { return LabelText; }

	/** Puts a new skin of the project button skin class into Button (the previous content moves to Slot_CustomContent). */
	static UTerUIButtonSkin* Wrap(UButton* Button, UTerUISkinStyle* InStyle, const FText& InLabel = FText());

	/** The skin inside a button, if any. */
	static UTerUIButtonSkin* FindIn(const UButton* Button);

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual bool ComputeHighlight() const override;
	virtual bool IsHighlightInputEnabled() const override;
	virtual void ApplyVisuals() override;

	UButton* GetOwningButton() const;

	/** Plays the style's ClickSound when the owning button is clicked. */
	UFUNCTION()
	void HandleButtonClicked();

	UPROPERTY(BlueprintReadOnly, Category="Ter|Skin", meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> Txt_DefaultLabel;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Skin", meta=(BindWidgetOptional))
	TObjectPtr<UNamedSlot> Slot_CustomContent;
};

/**
 * WBP_Option_Row_Container: one line of a list (label + controller). The row highlights while any widget in it has
 * focus or the mouse is over it, then inverts: its content (texts, nested skins, ITerUIInvertible widgets,
 * check boxes) switches to the surface color on the primary fill.
 */
UCLASS(Abstract, Blueprintable)
class TERUI_API UTerUIRowSkin : public UTerUISkinWidget
{
	GENERATED_BODY()

public:
	/** Optional label drawn by the row itself (left). Rows whose content already has a label leave it empty. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Skin")
	FText LabelText;

	UFUNCTION(BlueprintCallable, Category="Ter|Skin")
	void SetLabelText(const FText& InText);

	/** Sets the controller content (Slot_Controller). */
	UFUNCTION(BlueprintCallable, Category="Ter|Skin")
	void SetRowContent(UWidget* Content);

	UFUNCTION(BlueprintPure, Category="Ter|Skin")
	UWidget* GetRowContent() const;

	/** Creates a row of the project row skin class. */
	static UTerUIRowSkin* Create(UUserWidget* Owner, UTerUISkinStyle* InStyle);

protected:
	virtual void NativePreConstruct() override;
	virtual bool ComputeHighlight() const override;
	virtual void ApplyVisuals() override;

	// --- 라벨: 텍스트 블록이거나, 안에 Txt_Label 텍스트를 가진 유저 위젯(예: WBP_OptionsText)이다.
	UPROPERTY(BlueprintReadOnly, Category="Ter|Skin", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> Txt_Label;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Skin", meta=(BindWidgetOptional))
	TObjectPtr<UNamedSlot> Slot_Controller;

private:
	UTextBlock* GetLabelTextBlock() const;
};
