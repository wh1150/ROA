#include "UI/TargetInfo/TerTargetInfoProfile.h"

void UTerTargetInfoProfile::PostLoad()
{
    Super::PostLoad();

    if (ScanSequence.ArmorPlacement == ETerTargetInfoArmorPlacement::Inherit)
    {
        if (ShieldMode == ETerTargetInfoShieldMode::Summary)
        {
            ScanSequence.ArmorPlacement = ETerTargetInfoArmorPlacement::Combined;
        }
        else if (ShieldMode == ETerTargetInfoShieldMode::PerArmorRow)
        {
            ScanSequence.ArmorPlacement = ETerTargetInfoArmorPlacement::LeaderLine;
        }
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
