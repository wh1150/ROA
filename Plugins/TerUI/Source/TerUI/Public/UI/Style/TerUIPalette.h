#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TerUIPalette.generated.h"

class UButton;
class UCheckBox;

/**
 * Palette shared by materials and code. The values are the MPC_UI_Global defaults
 * (Project Settings > Ter UI Style > Palette), so changing the MPC restyles both.
 *
 * Inversion: a highlighted skin is drawn in the primary color and its content in the surface color.
 * A value T in 0..1 blends between the two (0 = primary content on surface, 1 = surface content on primary).
 */
namespace TerUIPalette
{
	TERUI_API FLinearColor Color(FName ParameterName, const FLinearColor& Fallback);

	inline FLinearColor Primary() { return Color(TEXT("Color_Primary"), FLinearColor::White); }
	inline FLinearColor Surface() { return Color(TEXT("Color_Surface"), FLinearColor(0.012f, 0.016f, 0.03f, 0.75f)); }
	inline FLinearColor SurfaceOpaque() { FLinearColor Result = Surface(); Result.A = 1.f; return Result; }
	inline FLinearColor Muted() { return Color(TEXT("Color_Muted"), FLinearColor(1.f, 1.f, 1.f, 0.25f)); }
	inline FLinearColor Warn() { return Color(TEXT("Color_Accent_Warn"), FLinearColor(1.f, 0.35f, 0.05f, 1.f)); }
	inline FLinearColor Clear() { return FLinearColor(0.f, 0.f, 0.f, 0.f); }

	/** Secondary text (descriptions, values that are not focused). */
	inline FLinearColor TextSecondary() { FLinearColor Result = Primary(); Result.A = 0.6f; return Result; }

	/** Content color for an inversion amount T (see above). */
	inline FLinearColor Content(const float T) { return FMath::Lerp(Primary(), SurfaceOpaque(), FMath::Clamp(T, 0.f, 1.f)); }

	/** Combines a skin's own highlight with the inversion of the row it sits on (highlighted on an inverted row = normal). */
	inline float CombineInversion(const float Highlight, const float ParentInvert) { return Highlight + ParentInvert - 2.f * Highlight * ParentInvert; }

	/** Removes a button's own brushes; a skin inside it draws the visuals. */
	TERUI_API void ClearButtonStyle(UButton* Button);

	/** Draws a check box with the toggle materials (Project Settings > Ter UI Style > Toggle); T inverts it for highlighted rows. */
	TERUI_API void StyleCheckBox(UCheckBox* CheckBox, float T = 0.f);
}

UINTERFACE(MinimalAPI, BlueprintType)
class UTerUIInvertible : public UInterface
{
	GENERATED_BODY()
};

/** Widgets inside a skin row that redraw themselves when the row inverts (sliders, gauges...). */
class TERUI_API ITerUIInvertible
{
	GENERATED_BODY()

public:
	/** 0 = drawn on the surface, 1 = drawn on the primary color. */
	virtual void SetSkinInversion(float Inversion) = 0;
};
