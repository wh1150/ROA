#include "Character/Suget/TerSugetFaceLibrary.h"
#include "UObject/UnrealType.h"

#if WITH_EDITOR
void UTerSugetFaceAnimation::PreEditChange(FProperty* PropertyAboutToChange)
{
    PreviousDuration = FMath::Max(0.001f, Duration);
    Super::PreEditChange(PropertyAboutToChange);
}

void UTerSugetFaceAnimation::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
    if (Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UTerSugetFaceAnimation, Duration))
    {
        Duration = FMath::Max(0.001f, Duration);
        const float Scale = Duration / PreviousDuration;
        for (FTerSugetFaceKey& Key : LeftKeys) Key.Time *= Scale;
        for (FTerSugetFaceKey& Key : RightKeys) Key.Time *= Scale;
    }
    Super::PostEditChangeProperty(Event);
}
#endif

bool UTerSugetFaceAnimation::Evaluate(float Time, const FTerSugetFacePreset& Base,
    FTerSugetFacePreset& Result) const
{
    Result = Base;
    const float Position = FMath::Clamp(Time, 0.0f, FMath::Max(0.001f, Duration));
    if (!EvaluateEye(LeftKeys, Position, Base.LeftEye, false, Result.LeftEye)
        || !EvaluateEye(RightKeys, Position, Base.RightEye, true, Result.RightEye))
    {
        Result = Base;
        return false;
    }
    return true;
}

TArray<FString> UTerSugetFaceAnimation::GetPoseNames() const
{
    TArray<FString> Names = {TEXT("None")};
    if (Library)
    {
        for (const TPair<FName, FTerSugetFacePreset>& Pose : Library->Poses)
        {
            if (!Pose.Key.IsNone()) Names.Add(Pose.Key.ToString());
        }
    }
    Names.Sort();
    return Names;
}

bool UTerSugetFaceAnimation::EvaluateEye(const TArray<FTerSugetFaceKey>& Keys, float Time,
    const FTerSugetEyeSettings& Base, bool bRight, FTerSugetEyeSettings& Result) const
{
    const FTerSugetFaceKey* Previous = nullptr;
    const FTerSugetFaceKey* Next = nullptr;
    // 작성 순서가 달라도 시각을 기준으로 주변 키를 찾는다. 잘못된 키는 재생 전에 거부한다.
    for (const FTerSugetFaceKey& Key : Keys)
    {
        if (Key.Time < 0.0f || Key.Time > Duration) return false;
        if (!Key.PoseName.IsNone() && (!Library || !Library->Poses.Contains(Key.PoseName)))
        {
            return false;
        }
        if (Key.Time <= Time && (!Previous || Key.Time >= Previous->Time)) Previous = &Key;
        if (Key.Time > Time && (!Next || Key.Time < Next->Time)) Next = &Key;
    }
    FTerSugetEyeSettings Start = Base;
    FTerSugetEyeSettings End = Base;
    if (Previous && !Previous->PoseName.IsNone())
    {
        const FTerSugetFacePreset& Pose = Library->Poses.FindChecked(Previous->PoseName);
        Start = bRight ? Pose.RightEye : Pose.LeftEye;
    }
    if (!Next)
    {
        Result = Start;
        return true;
    }
    if (!Next->PoseName.IsNone())
    {
        const FTerSugetFacePreset& Pose = Library->Poses.FindChecked(Next->PoseName);
        End = bRight ? Pose.RightEye : Pose.LeftEye;
    }
    const float StartTime = Previous ? Previous->Time : 0.0f;
    float Alpha = FMath::Clamp((Time - StartTime) / (Next->Time - StartTime), 0.0f, 1.0f);
    const ETerSugetFaceBlend Blend = Previous ? Previous->Blend : ETerSugetFaceBlend::Smooth;
    if (Blend == ETerSugetFaceBlend::Hold) Alpha = 0.0f;
    if (Blend == ETerSugetFaceBlend::Smooth) Alpha = Alpha * Alpha * (3.0f - 2.0f * Alpha);
    Result = BlendEyes(Start, End, Alpha);
    return true;
}

FTerSugetEyeSettings UTerSugetFaceAnimation::BlendEyes(const FTerSugetEyeSettings& Start,
    const FTerSugetEyeSettings& Target, float Alpha)
{
    FTerSugetEyeSettings Result;
    Result.Center = FMath::Lerp(Start.Center, Target.Center, Alpha);
    Result.HalfSize = FMath::Lerp(Start.HalfSize, Target.HalfSize, Alpha);
    // 회전은 0도/360도 경계를 넘어도 최단 각도로 보간한다.
    Result.Rotation = Start.Rotation
        + FMath::FindDeltaAngleDegrees(Start.Rotation, Target.Rotation) * Alpha;
    Result.CornerRadius = FMath::Lerp(Start.CornerRadius, Target.CornerRadius, Alpha);
    Result.OvalBlend = FMath::Lerp(Start.OvalBlend, Target.OvalBlend, Alpha);
    Result.TopTaper = FMath::Lerp(Start.TopTaper, Target.TopTaper, Alpha);
    Result.BottomTaper = FMath::Lerp(Start.BottomTaper, Target.BottomTaper, Alpha);
    Result.CurveBlend = FMath::Lerp(Start.CurveBlend, Target.CurveBlend, Alpha);
    Result.CurveBend = FMath::Lerp(Start.CurveBend, Target.CurveBend, Alpha);
    Result.CurveThickness = FMath::Lerp(Start.CurveThickness, Target.CurveThickness, Alpha);
    Result.UpperLidHeight = FMath::Lerp(Start.UpperLidHeight, Target.UpperLidHeight, Alpha);
    Result.UpperLidTilt = FMath::Lerp(Start.UpperLidTilt, Target.UpperLidTilt, Alpha);
    Result.UpperLidCurve = FMath::Lerp(Start.UpperLidCurve, Target.UpperLidCurve, Alpha);
    Result.LowerLidHeight = FMath::Lerp(Start.LowerLidHeight, Target.LowerLidHeight, Alpha);
    Result.LowerLidTilt = FMath::Lerp(Start.LowerLidTilt, Target.LowerLidTilt, Alpha);
    Result.LowerLidCurve = FMath::Lerp(Start.LowerLidCurve, Target.LowerLidCurve, Alpha);
    Result.Color = FMath::Lerp(Start.Color, Target.Color, Alpha);
    Result.Emission = FMath::Lerp(Start.Emission, Target.Emission, Alpha);
    return Result;
}
