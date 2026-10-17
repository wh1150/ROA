#include "UI/Style/TerUIPalette.h"

#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Materials/MaterialParameterCollection.h"
#include "UI/Style/TerUIStyleSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerUIPalette)

namespace TerUIPalette
{
	FLinearColor Color(const FName ParameterName, const FLinearColor& Fallback)
	{
		static TWeakObjectPtr<UMaterialParameterCollection> CachedPalette;
		UMaterialParameterCollection* Palette = CachedPalette.Get();
		if (!Palette)
		{
			Palette = UTerUIStyleSettings::Get().Palette.LoadSynchronous();
			CachedPalette = Palette;
		}
		const FCollectionVectorParameter* Parameter = Palette ? Palette->GetVectorParameterByName(ParameterName) : nullptr;
		return Parameter ? Parameter->DefaultValue : Fallback;
	}

	void ClearButtonStyle(UButton* Button)
	{
		if (!Button) { return; }
		FButtonStyle Style = Button->GetStyle();
		FSlateBrush None;
		None.DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.Normal = None;
		Style.Hovered = None;
		Style.Pressed = None;
		Style.Disabled = None;
		Style.NormalPadding = FMargin(0.f);
		Style.PressedPadding = FMargin(0.f);
		Button->SetStyle(Style);
		Button->SetBackgroundColor(FLinearColor::White);
	}

	void StyleCheckBox(UCheckBox* CheckBox, const float T)
	{
		if (!CheckBox) { return; }
		FCheckBoxStyle Style = CheckBox->GetWidgetStyle();
		const FLinearColor On = Content(T);
		FLinearColor Off = On;
		Off.A *= 0.45f;
		for (FSlateBrush* Brush : {&Style.CheckedImage, &Style.CheckedHoveredImage, &Style.CheckedPressedImage}) { Brush->TintColor = FSlateColor(On); }
		for (FSlateBrush* Brush : {&Style.UncheckedImage, &Style.UncheckedHoveredImage, &Style.UncheckedPressedImage}) { Brush->TintColor = FSlateColor(Off); }
		CheckBox->SetWidgetStyle(Style);
	}
}
