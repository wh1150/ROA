#pragma once

#include "Framework/Text/TextLayout.h"
#include "GameFramework/Actor.h"
#include "TerCinematicTextActor.generated.h"

class UCanvas;
class UFont;

/**
 * Screen text for Level Sequences. Add it to a sequence (spawnable) and key Text / Opacity / ScreenPosition / FontSize / Color.
 * Drawn on the view of the world it lives in: editor viewports (Sequencer preview) and game / PIE viewports.
 * Position and size are relative to the view (1080 px tall reference), so they match across viewport sizes and camera aspect bars.
 */
UCLASS(Blueprintable)
class TERGAME_API ATerCinematicTextActor : public AActor
{
	GENERATED_BODY()

public:
	ATerCinematicTextActor();

	/** Multi-line text is allowed (Shift+Enter). Empty text draws nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category="Cinematic Text", meta=(MultiLine=true))
	FText Text;

	/** 0 = hidden, 1 = fully visible. Key this for fades. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category="Cinematic Text", meta=(ClampMin="0", ClampMax="1"))
	float Opacity = 1.f;

	/** Where the text's pivot sits on the view: (0,0) top left, (1,1) bottom right. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category="Cinematic Text")
	FVector2D ScreenPosition = FVector2D(0.5, 0.5);

	/** Point of the text placed at ScreenPosition: (0.5,0.5) centered, (0,0) top left, (0.5,1) bottom center. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Text")
	FVector2D Pivot = FVector2D(0.5, 0.5);

	/** Alignment of the lines of multi-line text within the text block. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Text")
	TEnumAsByte<ETextJustify::Type> Justification = ETextJustify::Center;

	/** Font size in pixels on a 1080 px tall view (scaled with the actual view height). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category="Cinematic Text", meta=(ClampMin="1"))
	float FontSize = 48.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category="Cinematic Text")
	FLinearColor Color = FLinearColor::White;

	/** Runtime (composite) font with Korean glyphs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Text|Style")
	TObjectPtr<UFont> Font;

	/** Typeface inside Font (e.g. Regular, Bold). None = the font's default. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Text|Style")
	FName Typeface;

	/** Extra space between letters (1/1000 em, like UMG). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, Category="Cinematic Text|Style")
	int32 LetterSpacing = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Text|Style")
	bool bShadow = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Text|Style", meta=(EditCondition="bShadow"))
	FLinearColor ShadowColor = FLinearColor(0.f, 0.f, 0.f, 0.6f);

	/** Shadow offset in pixels on a 1080 px tall view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Text|Style", meta=(EditCondition="bShadow"))
	FVector2D ShadowOffset = FVector2D(2.0, 2.0);

protected:
	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;

private:
	void DrawText(UCanvas* Canvas, APlayerController* PlayerController);

	FDelegateHandle GameDrawHandle;
	FDelegateHandle EditorDrawHandle;
	/** Game and editor draw hooks can both fire for one view; draw once per canvas per frame. */
	uint64 LastDrawFrame = 0;
	const void* LastDrawCanvas = nullptr;
};
