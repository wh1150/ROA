#include "UI/TargetInfo/TerTargetInfoProfile.h"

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
