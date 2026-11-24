#include "UI/Acquisition/TerAcquisitionBannerSettings.h"

#include "Items/TerItemTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerAcquisitionBannerSettings)

UTerAcquisitionBannerSettings::UTerAcquisitionBannerSettings()
{
	CategoryRules.Add(TerItemTags::Category_Equipment, ETerAcquisitionBannerKind::Major);
}
