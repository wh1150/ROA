#include "UI/Style/TerUIPalette.h"

#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Materials/MaterialInstanceDynamic.h"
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
		const UTerUIStyleSettings& Settings = UTerUIStyleSettings::Get();
		UMaterialInterface* FrameMaterial = Settings.ToggleFrameMaterial.LoadSynchronous();
		UMaterialInterface* CheckMaterial = Settings.ToggleCheckMaterial.LoadSynchronous();
		if (!FrameMaterial || !CheckMaterial) { return; }
		// The brushes keep the check box's own material instances; later calls (row inversion) only update them.
		FCheckBoxStyle Style = CheckBox->GetWidgetStyle();
		UMaterialInstanceDynamic* Frame = Cast<UMaterialInstanceDynamic>(Style.BackgroundImage.GetResourceObject());
		UMaterialInstanceDynamic* Check = Cast<UMaterialInstanceDynamic>(Style.CheckedImage.GetResourceObject());
		if (!Frame || !Check || Frame->Parent != FrameMaterial || Check->Parent != CheckMaterial)
		{
			Frame = UMaterialInstanceDynamic::Create(FrameMaterial, CheckBox);
			Check = UMaterialInstanceDynamic::Create(CheckMaterial, CheckBox);
			const auto MaterialBrush = [](UMaterialInstanceDynamic* Material)
			{
				// The SDF draws in units of its Size parameter, so the brush is drawn at that size.
				FLinearColor Size(24.f, 24.f, 0.f, 0.f);
				Material->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Size")), Size);
				FSlateBrush Brush;
				Brush.SetResourceObject(Material);
				Brush.ImageSize = FVector2D(Size.R, Size.G);
				return Brush;
			};
			FSlateBrush None;
			None.DrawAs = ESlateBrushDrawType::NoDrawType;
			Style.BackgroundImage = Style.BackgroundHoveredImage = Style.BackgroundPressedImage = MaterialBrush(Frame);
			Style.CheckedImage = Style.CheckedHoveredImage = Style.CheckedPressedImage = MaterialBrush(Check);
			Style.UncheckedImage = Style.UncheckedHoveredImage = Style.UncheckedPressedImage = None;
			// The check image is tinted by the foreground color; the materials already draw the palette colors.
			const FSlateColor White(FLinearColor::White);
			Style.ForegroundColor = Style.HoveredForeground = Style.PressedForeground = White;
			Style.CheckedForeground = Style.CheckedHoveredForeground = Style.CheckedPressedForeground = White;
			CheckBox->SetWidgetStyle(Style);
		}
		Frame->SetScalarParameterValue(TEXT("Invert"), T);
		Check->SetScalarParameterValue(TEXT("Invert"), T);
	}
}
