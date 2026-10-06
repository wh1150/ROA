#include "TerSugetEyeContour.h"

UTerSugetEyeContour::UTerSugetEyeContour()
{
    Points = MakeDefaultPoints();
}

TArray<FTerSugetContourPoint> UTerSugetEyeContour::MakeDefaultPoints()
{
    // 위쪽 0번 점부터 시계 방향으로 8점을 만든다. 반경은 셰이더의 윤곽 좌표와 맞춘다.
    TArray<FTerSugetContourPoint> Points;
    Points.SetNum(PointCount);
    const FVector2D Radius(0.2, 0.32);
    const double HandleScale = 4.0 / 3.0 * FMath::Tan(PI / (2.0 * PointCount));
    // 각 구간의 타원 호를 3차 베지어로 근사하며 양쪽 핸들은 점의 접선 방향을 따른다.
    for (int32 Index = 0; Index < PointCount; ++Index)
    {
        const double Angle = Index * 2.0 * PI / PointCount - PI / 2.0;
        FTerSugetContourPoint& Point = Points[Index];
        Point.Position
            = FVector2D(0.5, 0.5) + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
        Point.Outgoing = FVector2D(-FMath::Sin(Angle), FMath::Cos(Angle)) * Radius * HandleScale;
        Point.Incoming = -Point.Outgoing;
    }
    return Points;
}

bool UTerSugetEyeContour::IsValidContour() const
{
    if (Points.Num() != PointCount) return false;
    for (const FTerSugetContourPoint& Point : Points)
    {
        if (Point.Position.ContainsNaN() || Point.Incoming.ContainsNaN()
            || Point.Outgoing.ContainsNaN())
            return false;
    }
    return true;
}

bool UTerSugetEyeContour::BlendPoints(const TArray<FTerSugetContourPoint>& A,
    const TArray<FTerSugetContourPoint>& B, float Alpha, TArray<FTerSugetContourPoint>& Result)
{
    // 점 번호끼리 대응한다. 임시 배열에 전부 검증한 뒤 반영하여 실패 시 기존 출력을 보존한다.
    if (A.Num() != PointCount || B.Num() != PointCount || !FMath::IsFinite(Alpha)) return false;
    TArray<FTerSugetContourPoint> Blended;
    Blended.SetNum(PointCount);
    Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
    for (int32 Index = 0; Index < PointCount; ++Index)
    {
        const FTerSugetContourPoint& Start = A[Index];
        const FTerSugetContourPoint& End = B[Index];
        if (Start.Position.ContainsNaN() || Start.Incoming.ContainsNaN()
            || Start.Outgoing.ContainsNaN() || End.Position.ContainsNaN()
            || End.Incoming.ContainsNaN() || End.Outgoing.ContainsNaN())
            return false;
        Blended[Index].Position = FMath::Lerp(Start.Position, End.Position, Alpha);
        Blended[Index].Incoming = FMath::Lerp(Start.Incoming, End.Incoming, Alpha);
        Blended[Index].Outgoing = FMath::Lerp(Start.Outgoing, End.Outgoing, Alpha);
        Blended[Index].bSmooth = Alpha < 0.5f ? Start.bSmooth : End.bSmooth;
    }
    Result = MoveTemp(Blended);
    return true;
}

FVector2D UTerSugetEyeContour::EvaluateSegment(int32 Index, float Alpha) const
{
    // 마지막 점의 다음은 0번이다. 상대 핸들을 절대 제어점으로 바꿔 닫힌 베지어를 평가한다.
    if (!IsValidContour() || !Points.IsValidIndex(Index)) return FVector2D::ZeroVector;
    const FTerSugetContourPoint& A = Points[Index];
    const FTerSugetContourPoint& B = Points[(Index + 1) % PointCount];
    const double T = FMath::Clamp(Alpha, 0.0f, 1.0f);
    const double U = 1.0 - T;
    return U * U * U * A.Position + 3.0 * U * U * T * (A.Position + A.Outgoing)
        + 3.0 * U * T * T * (B.Position + B.Incoming) + T * T * T * B.Position;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetContourTest, "Ter.SugetFace.ContourGeometry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSugetContourTest::RunTest(const FString& Parameters)
{
    UTerSugetEyeContour* Eye = NewObject<UTerSugetEyeContour>();
    TestTrue(TEXT("Default fixed contour"), Eye->IsValidContour());
    for (int32 Index = 0; Index < Eye->PointCount; ++Index)
    {
        TestTrue(TEXT("Segment begins at point"),
            Eye->EvaluateSegment(Index, 0).Equals(Eye->Points[Index].Position));
        TestTrue(TEXT("Closed segment ends at next point"),
            Eye->EvaluateSegment(Index, 1).Equals(
                Eye->Points[(Index + 1) % Eye->PointCount].Position));
    }
    TArray<FTerSugetContourPoint> Target = Eye->Points;
    Target[2].Position.X += 0.1;
    Target[2].Outgoing.Y += 0.04;
    TArray<FTerSugetContourPoint> Result;
    TestTrue(
        TEXT("Point correspondence blend"), Eye->BlendPoints(Eye->Points, Target, 0.5f, Result));
    TestTrue(TEXT("Point midpoint"),
        Result[2].Position.Equals((Eye->Points[2].Position + Target[2].Position) * 0.5));
    TestTrue(TEXT("Handle midpoint"),
        Result[2].Outgoing.Equals((Eye->Points[2].Outgoing + Target[2].Outgoing) * 0.5));
    Target.Pop();
    TestFalse(TEXT("Different point counts refused"),
        Eye->BlendPoints(Eye->Points, Target, 0.5f, Result));
    TestEqual(TEXT("Invalid blend leaves output intact"), Result.Num(), Eye->PointCount);
    Eye->Points.Pop();
    TestFalse(TEXT("Missing point refuses rendering"), Eye->IsValidContour());
    return true;
}
#endif
