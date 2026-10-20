#include "Suget/TerSugetFaceLibrary.h"
#include "UObject/UnrealType.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Curves/CurveFloat.h"

bool UTerSugetFaceAnimation::Evaluate(
    float Time, const FTerSugetFacePreset& Base, FTerSugetFacePreset& Result) const
{
    // 좌우 중 하나라도 실패하면 기준 얼굴을 반환하여 절반만 적용된 포즈를 만들지 않는다.
    Result = Base;
    const float Position = FMath::Clamp(Time, 0.0f, FMath::Max(0.001f, Duration));
    if (!EvaluateEye(LeftKeys, Position, Base.LeftEye, false, Result.LeftEye)
        || !EvaluateEye(RightKeys, Position, Base.RightEye, true, Result.RightEye))
    {
        Result = Base;
        return false;
    }
    // 포즈를 먼저 평가하고 키가 있는 수치 커브만 덮어쓴다. 시선 합성은 컴포넌트가 수행한다.
    LeftCurves.Apply(Position, Result.LeftEye);
    RightCurves.Apply(Position, Result.RightEye);
    return true;
}

void FTerSugetEyeAnimationCurves::Apply(float Time, FTerSugetEyeSettings& Eye) const
{
    double Values[] = {Eye.Center.X, Eye.Center.Y, Eye.HalfSize.X, Eye.HalfSize.Y, Eye.Rotation};
    for (int32 Index = 0; Index < 5; ++Index)
    {
        if (Channels[Index].GetNumKeys() == 0) continue;
        const float Value = Channels[Index].Eval(Time);
        if (FMath::IsFinite(Value)) Values[Index] = Value;
    }
    Eye.Center = FVector2D(Values[0], Values[1]);
    Eye.HalfSize = FVector2D(FMath::Max(0.0001, Values[2]), FMath::Max(0.0001, Values[3]));
    Eye.Rotation = Values[4];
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
            return false;
        if (Key.Time <= Time && (!Previous || Key.Time >= Previous->Time)) Previous = &Key;
        if (Key.Time > Time && (!Next || Key.Time < Next->Time)) Next = &Key;
    }
    FTerSugetEyeSettings Start = Base;
    FTerSugetEyeSettings End = Base;
    // None 키는 재생 시작 얼굴이다. 키 이후 구간이 없으면 마지막 포즈를 그대로 유지한다.
    if (Previous && !Previous->PoseName.IsNone())
    {
        const FTerSugetFacePreset& Pose = Library->Poses.FindChecked(Previous->PoseName);
        Start = bRight ? Pose.RightEye : Pose.LeftEye;
    }
    if (!Next)
    {
        TArray<FTerSugetContourPoint> Checked;
        if ((!Library || !Library->bUseTextureAtlas)
            && !UTerSugetEyeContour::BlendPoints(Start.ContourPoints, Start.ContourPoints, 0, Checked))
            return false;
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
    if (Blend == ETerSugetFaceBlend::Curve && Previous)
    {
        // 키 자체의 커브를 우선하고, 이전에 연결한 외부 에셋도 계속 지원한다.
        const FRichCurve* Curve = Previous->TransitionBlend.GetNumKeys() > 0
            ? &Previous->TransitionBlend
            : (Previous->TransitionCurve ? &Previous->TransitionCurve->FloatCurve : nullptr);
        const float CurvedAlpha = Curve && Curve->GetNumKeys() > 0 ? Curve->Eval(Alpha) : Alpha;
        if (!FMath::IsFinite(CurvedAlpha)) return false;
        Alpha = FMath::Clamp(CurvedAlpha, 0.0f, 1.0f);
    }
    if (Blend == ETerSugetFaceBlend::Hold) Alpha = 0.0f;
    if (Blend == ETerSugetFaceBlend::Smooth) Alpha = Alpha * Alpha * (3.0f - 2.0f * Alpha);
    // 모든 눈 모양은 같은 번호의 8점과 핸들을 보간한다.
    TArray<FTerSugetContourPoint> Checked;
    if ((!Library || !Library->bUseTextureAtlas)
        && !UTerSugetEyeContour::BlendPoints(Start.ContourPoints, End.ContourPoints, Alpha, Checked))
        return false;
    Result = BlendEyes(Start, End, Alpha);
    // 이미지 인덱스는 전환 커브의 값과 무관하게 실제 다음 포즈 키 시각에만 교체한다.
    Result.AtlasFrame = Start.AtlasFrame;
    return true;
}

FTerSugetEyeSettings UTerSugetFaceAnimation::BlendEyes(
    const FTerSugetEyeSettings& Start, const FTerSugetEyeSettings& Target, float Alpha)
{
    FTerSugetEyeSettings Result;
    Result.ContourPoints = Start.ContourPoints;
    if (Alpha >= 1)
        Result.ContourPoints = Target.ContourPoints;
    else if (!Start.ContourPoints.IsEmpty() && !Target.ContourPoints.IsEmpty())
    {
        UTerSugetEyeContour::BlendPoints(
            Start.ContourPoints, Target.ContourPoints, Alpha, Result.ContourPoints);
    }
    // 텍스처 프레임은 윤곽처럼 보간하지 않는다. 다음 키에 도달할 때 정확히 교체한다.
    Result.AtlasFrame = Alpha >= 1 ? Target.AtlasFrame : Start.AtlasFrame;
    Result.Center = FMath::Lerp(Start.Center, Target.Center, Alpha);
    Result.HalfSize = FMath::Lerp(Start.HalfSize, Target.HalfSize, Alpha);
    // 회전은 0도/360도 경계를 넘어도 최단 각도로 보간한다.
    Result.Rotation
        = Start.Rotation + FMath::FindDeltaAngleDegrees(Start.Rotation, Target.Rotation) * Alpha;
    Result.Color = FMath::Lerp(Start.Color, Target.Color, Alpha);
    Result.Emission = FMath::Lerp(Start.Emission, Target.Emission, Alpha);
    return Result;
}

// 에디터 전체 길이 변경은 기존 키의 비율을 유지한다.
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
        for (FTerSugetFaceKey& Key : LeftKeys)
            Key.Time *= Scale;
        for (FTerSugetFaceKey& Key : RightKeys)
            Key.Time *= Scale;
        // 시간을 늘려도 커브의 모양과 가중 탄젠트 길이는 유지한다.
        for (FTerSugetEyeAnimationCurves* Curves : {&LeftCurves, &RightCurves})
        {
            for (FRichCurve& Curve : Curves->Channels)
            {
                TArray<FRichCurveKey> Keys = Curve.GetCopyOfKeys();
                for (FRichCurveKey& Key : Keys)
                {
                    const float ArriveX = Key.ArriveTangentWeight
                        / FMath::Sqrt(1 + FMath::Square(Key.ArriveTangent));
                    const float LeaveX = Key.LeaveTangentWeight
                        / FMath::Sqrt(1 + FMath::Square(Key.LeaveTangent));
                    Key.Time *= Scale;
                    Key.ArriveTangent /= Scale;
                    Key.LeaveTangent /= Scale;
                    Key.ArriveTangentWeight = ArriveX * FMath::Sqrt(
                        FMath::Square(Scale) + FMath::Square(Key.ArriveTangent * Scale));
                    Key.LeaveTangentWeight = LeaveX * FMath::Sqrt(
                        FMath::Square(Scale) + FMath::Square(Key.LeaveTangent * Scale));
                }
                Curve.SetKeys(Keys);
            }
        }
    }
    Super::PostEditChangeProperty(Event);
}
#endif

void UTerSugetFaceLibrary::WriteAtlasParameters(
    UMaterialInstanceDynamic* Material, const FTerSugetFacePreset& Pose) const
{
    if (!Material) return;
    WriteAtlasConfiguration(Material);
    static const FName LeftFrameName(TEXT("LeftEyeAtlasFrame"));
    static const FName RightFrameName(TEXT("RightEyeAtlasFrame"));
    const int32 FrameCount = FMath::Clamp(AtlasColumns, 1, 1024)
        * FMath::Clamp(AtlasRows, 1, 1024);
    Material->SetScalarParameterValue(LeftFrameName,
        FMath::Clamp(Pose.LeftEye.AtlasFrame, 0, FrameCount - 1));
    Material->SetScalarParameterValue(RightFrameName,
        FMath::Clamp(Pose.RightEye.AtlasFrame, 0, FrameCount - 1));
}

void UTerSugetFaceLibrary::WriteAtlasConfiguration(UMaterialInstanceDynamic* Material) const
{
    if (!Material) return;
    static const FName TextureName(TEXT("FaceAtlas"));
    static const FName GridName(TEXT("AtlasGrid"));
    static const FName TexelName(TEXT("AtlasTexel"));
    static const FName ReferenceSizeName(TEXT("AtlasReferenceHalfSize"));
    static const FName VisibleName(TEXT("AtlasVisible"));
    const int32 Columns = FMath::Clamp(AtlasColumns, 1, 1024);
    const int32 Rows = FMath::Clamp(AtlasRows, 1, 1024);
    Material->SetTextureParameterValue(TextureName, AtlasTexture);
    Material->SetVectorParameterValue(GridName, FLinearColor(Columns, Rows, 0, 0));
    Material->SetVectorParameterValue(TexelName, FLinearColor(
        AtlasTexture ? 1.0f / FMath::Max(1, AtlasTexture->GetSizeX()) : 0,
        AtlasTexture ? 1.0f / FMath::Max(1, AtlasTexture->GetSizeY()) : 0, 0, 0));
    Material->SetVectorParameterValue(ReferenceSizeName, FLinearColor(
        FMath::Max(0.0001, AtlasReferenceHalfSize.X),
        FMath::Max(0.0001, AtlasReferenceHalfSize.Y), 0, 0));
    Material->SetScalarParameterValue(VisibleName, AtlasTexture ? 1 : 0);
}
