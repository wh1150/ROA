#include "UI/Style/TerUIStyleSettings.h"

void UTerUIStyleSettings::GetPreloadPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	const auto AddPath = [&OutPaths](const FSoftObjectPath& Path)
	{
		if (Path.IsValid())
		{
			OutPaths.AddUnique(Path);
		}
	};

	AddPath(Palette.ToSoftObjectPath());
	AddPath(ButtonSkinClass.ToSoftObjectPath());
	AddPath(RowSkinClass.ToSoftObjectPath());
	AddPath(PanelFrameClass.ToSoftObjectPath());
	AddPath(ToggleFrameMaterial.ToSoftObjectPath());
	AddPath(ToggleCheckMaterial.ToSoftObjectPath());
	AddPath(UISoundClass.ToSoftObjectPath());
	AddPath(CategoryTabStyle.ToSoftObjectPath());
	AddPath(OptionRowStyle.ToSoftObjectPath());
	AddPath(ActionStyle.ToSoftObjectPath());
	AddPath(PanelMainStyle.ToSoftObjectPath());
	AddPath(PanelSubGroupStyle.ToSoftObjectPath());
	AddPath(BodyTextStyle.ToSoftObjectPath());
	AddPath(BodySmallTextStyle.ToSoftObjectPath());
}
