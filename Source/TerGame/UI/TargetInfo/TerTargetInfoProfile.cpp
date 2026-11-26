#include "UI/TargetInfo/TerTargetInfoProfile.h"

void UTerTargetInfoProfile::PostLoad()
{
    Super::PostLoad();

    if (ScanSequence.ArmorPlacement == ETerTargetInfoArmorPlacement::Inherit)
    {
        ScanSequence.ArmorPlacement = ShieldMode == ETerTargetInfoShieldMode::Summary
            ? ETerTargetInfoArmorPlacement::Combined : ETerTargetInfoArmorPlacement::BelowHealth;
    }
    else if (ScanSequence.ArmorPlacement == ETerTargetInfoArmorPlacement::LeaderLine)
    {
        ScanSequence.ArmorPlacement = ETerTargetInfoArmorPlacement::BelowHealth;
    }
    ShieldMode = ETerTargetInfoShieldMode::Inherit;
}

void UTerTargetInfoProfile::CollectAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
    for (const TSoftObjectPtr<UCurveFloat>* Curve : {&ScanSequence.CornerCurve,
        &ScanSequence.ExitCurve, &ScanSequence.DotMoveCurve, &ScanSequence.DotFadeOutCurve,
        &ScanSequence.ArmorLeaderCurve})
    {
        if (!Curve->IsNull())
        {
            OutPaths.AddUnique(Curve->ToSoftObjectPath());
        }
    }
}
