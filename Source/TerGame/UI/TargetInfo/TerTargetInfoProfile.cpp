#include "UI/TargetInfo/TerTargetInfoProfile.h"

#include "UObject/UnrealType.h"

#if WITH_EDITOR
bool UTerTargetInfoProfile::CanEditChange(const FProperty* InProperty) const
{
    if (!InProperty || !Super::CanEditChange(InProperty)) return false;

    const FSoftObjectPath& DefaultPath = GetDefault<UTerTargetInfoProfileSettings>()->DefaultProfile.ToSoftObjectPath();
    const bool bIsDefaultProfile = DefaultPath == FSoftObjectPath(this);
    const bool bEditBaseValues = bIsDefaultProfile || DefaultPath.IsNull();
    const FName PropertyName = InProperty->GetFName();

    if (PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, bOverrideAnchors)
        || PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, bOverridePresentation)
        || PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, bOverrideScanSequence)
        || PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, bOverrideTargetLeaderSettings))
    {
        return !bIsDefaultProfile;
    }
    if (bEditBaseValues) return true;

    if (PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, MeshComponentName)
        || PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, AreaBonesOrSockets)
        || PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, MinimumAreaSize)
        || PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, HealthBoneOrSocket))
    {
        return bOverrideAnchors;
    }
    if (PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, HealthMode)
        || PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, ShieldMode)
        || PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, bConstrainArmorMarkersToBody))
    {
        return bOverridePresentation;
    }
    if (PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, ScanSequence)) return bOverrideScanSequence;
    if (PropertyName == GET_MEMBER_NAME_CHECKED(UTerTargetInfoProfile, LeaderLine)) return bOverrideTargetLeaderSettings;
    return true;
}
#endif

void UTerTargetInfoProfile::CollectAssetPaths(TArray<FSoftObjectPath>& OutPaths, bool bIncludeDefaultSettings) const
{
    const bool bUseStandaloneProfile = GetDefault<UTerTargetInfoProfileSettings>()->DefaultProfile.IsNull();
    if (bIncludeDefaultSettings || bUseStandaloneProfile || bOverrideScanSequence)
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
    if ((bIncludeDefaultSettings || bUseStandaloneProfile || bOverrideTargetLeaderSettings)
        && LeaderLine.bOverride && LeaderLine.bEnabled && !LeaderLine.Curve.IsNull())
    {
        OutPaths.AddUnique(LeaderLine.Curve.ToSoftObjectPath());
    }
}
