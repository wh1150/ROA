#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIUserWidget.h"
#include "TerUIPanelFrame.generated.h"

class UCommonTextBlock;
class UImage;
class UMaterialInstanceDynamic;
class UNamedSlot;
class UTerUISkinStyle;
class UTerUISkinWidget;
class UWidgetAnimation;

/**
 * WBP_Panel_Frame: shared container frame (options panel, description box, popups, menus, later inventory/shop).
 * Bg_Surface draws the SDF box, Img_GridPattern the dot matrix, Deco_Corners the corner crosses; content goes in
 * Slot_PanelContent.
 *
 * Intro (PlayIntro): Anim_Intro holds phase 1 (corner anchors snap in) and phase 2 (UnfoldAlpha opens the surface).
 * Phase 3 boots the skins inside the content one after another (BootStartTime + index * BootStagger), each playing
 * its own Anim_Boot. All timings are edited in the WBP (Animation panel and Class Defaults).
 */
UCLASS(Abstract, Blueprintable)
class TERUI_API UTerUIPanelFrame : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	UTerUIPanelFrame(const FObjectInitializer& ObjectInitializer);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Panel")
	TObjectPtr<UTerUISkinStyle> Style;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Panel")
	bool bShowCornerCross = true;

	/** 45 degree corner cut in px (overrides the material default). Negative keeps the material value. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Panel")
	float ChamferSize = -1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Panel")
	FText HeaderTitle;

	/** Plays the intro whenever the frame appears: when constructed and when shown again after being hidden (popups). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Panel|Intro")
	bool bPlayIntroOnConstruct = true;

	/** Phase 3 start, seconds after the intro starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Panel|Intro", meta=(ClampMin="0"))
	float BootStartTime = 0.12f;

	/** Delay between skins booting top to bottom. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Panel|Intro", meta=(ClampMin="0"))
	float BootStagger = 0.02f;

	/** 0 folded .. 1 open (vertical scale of the surface and pattern). Keyed by Anim_Intro. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetUnfoldAlpha, Interp, Category="Ter|Panel|Intro")
	float UnfoldAlpha = 1.f;

	UFUNCTION(BlueprintSetter)
	void SetUnfoldAlpha(float InAlpha);

	UFUNCTION(BlueprintCallable, Category="Ter|Panel")
	void SetHeaderTitle(const FText& InTitle);

	/** Phases 1-3. */
	UFUNCTION(BlueprintCallable, Category="Ter|Panel")
	void PlayIntro();

	/** Phase 3 only, for the skins under Root (default: the whole content). Used when a page or tab changes. */
	UFUNCTION(BlueprintCallable, Category="Ter|Panel")
	void PlayBoot(UWidget* Root = nullptr);

protected:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Panel", meta=(BindWidgetOptional))
	TObjectPtr<UImage> Bg_Surface;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Panel", meta=(BindWidgetOptional))
	TObjectPtr<UImage> Img_GridPattern;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Panel", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> Deco_Corners;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Panel", meta=(BindWidgetOptional))
	TObjectPtr<UNamedSlot> Slot_PanelContent;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Panel", meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> Txt_Header;

	/** Hairline under the header; hidden with it. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|Panel", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> Img_HeaderDivider;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Ter|Panel", meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> Anim_Intro;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SurfaceMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PatternMaterial;

private:
	struct FPendingBoot
	{
		TWeakObjectPtr<UTerUISkinWidget> Skin;
		float Delay = 0.f;
	};
	void ApplyStyle();
	void UpdateMaterialSizes();
	/** Schedules the shown skins under Root on the boot clock, StartDelay from now. */
	void QueueBoot(UWidget* Root, float StartDelay);
	TArray<FPendingBoot> PendingBoots;
	float BootElapsed = 0.f;
	float IntroBootStart = 0.f;
	/** Frame number of the last tick; a gap means the frame was hidden and is now shown again. */
	uint64 LastTickFrame = 0;
	bool bIntroPending = false;
	FVector2D AppliedSize = FVector2D::ZeroVector;
};
