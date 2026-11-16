#include "UI/Viewmodel/TerModuleInfoViewModel.h"

void UTerModuleInfoViewModel::UpdateDescription(const FText& Value)
{
    UE_MVVM_SET_PROPERTY_VALUE(Description, Value);
}

void UTerModuleInfoViewModel::UpdatePower(const FText& Value)
{
    UE_MVVM_SET_PROPERTY_VALUE(PowerText, Value);
}

void UTerModuleInfoViewModel::UpdateSetHeading(const FText& Value)
{
    UE_MVVM_SET_PROPERTY_VALUE(SetHeading, Value);
}

void UTerModuleInfoViewModel::UpdateSpecialHeading(const FText& Value)
{
    UE_MVVM_SET_PROPERTY_VALUE(SpecialHeading, Value);
}

void UTerModuleInfoViewModel::UpdateHeaderColors(const FLinearColor& Normal, const FLinearColor& Set,
    const FLinearColor& Special, const FLinearColor& Power)
{
    const FSlateColor NormalColor(Normal);
    const FSlateColor SetColor(Set);
    const FSlateColor SpecialColor(Special);
    const FSlateColor WattColor(Power);
    UE_MVVM_SET_PROPERTY_VALUE(NormalHeaderColor, NormalColor);
    UE_MVVM_SET_PROPERTY_VALUE(SetHeaderColor, SetColor);
    UE_MVVM_SET_PROPERTY_VALUE(SpecialHeaderColor, SpecialColor);
    UE_MVVM_SET_PROPERTY_VALUE(PowerColor, WattColor);
}

void UTerModuleEffectLineViewModel::UpdateText(const FText& Value)
{
    UE_MVVM_SET_PROPERTY_VALUE(EffectText, Value);
}

void UTerModuleEffectLineViewModel::UpdateAppearance(
    const FLinearColor& TextColor, const FLinearColor& ImageColor, bool bShowIcon)
{
    const FSlateColor Color(TextColor);
    UE_MVVM_SET_PROPERTY_VALUE(EffectColor, Color);
    UE_MVVM_SET_PROPERTY_VALUE(IconColor, ImageColor);
    const ESlateVisibility Visibility = bShowIcon
        ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
    UE_MVVM_SET_PROPERTY_VALUE(IconVisibility, Visibility);
}
