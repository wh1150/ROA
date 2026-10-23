#include "UI/Foundation/TerUIEffectLibrary.h"

#include "Curves/CurveFloat.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerUIEffectsTest, "Ter.UI.Effects.Shared",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerUIEffectsTest::RunTest(const FString& Parameters)
{
    const FTerUITextDecodeCache Cache = UTerUIEffectLibrary::PrepareTextDecode(TEXT("눈🙂 A"), TEXT("X"), 42);
    TestEqual(TEXT("Unicode glyph boundaries include emoji as one glyph"), Cache.Glyphs.Num(), 4);
    TestEqual(TEXT("Before 30 percent only whitespace is preserved"),
        UTerUIEffectLibrary::EvaluateTextDecode(Cache, 0.29f), TEXT("XX X"));
    TestEqual(TEXT("Completed cache restores the exact source"),
        UTerUIEffectLibrary::EvaluateTextDecode(Cache, 1.0f), TEXT("눈🙂 A"));
    TestTrue(TEXT("Same seed produces the same restore order"), Cache.RestoreProgress
        == UTerUIEffectLibrary::PrepareTextDecode(TEXT("눈🙂 A"), TEXT("X"), 42).RestoreProgress);
    TestEqual(TEXT("Empty random alphabet has a safe fallback"),
        UTerUIEffectLibrary::MakeScrambledText(TEXT("ABC"), 0.0f, TEXT("")), TEXT("???"));
    TestEqual(TEXT("Empty source has no decode output"),
        UTerUIEffectLibrary::MakeScrambledText(TEXT(""), 0.0f, TEXT("X")), TEXT(""));

    TestEqual(TEXT("Appear remains hidden before start"),
        UTerUIEffectLibrary::GetTextAppearAlpha(-0.01f, 0.2f, 0.04f), 0.0f);
    TestEqual(TEXT("Zero duration appear settles visible"),
        UTerUIEffectLibrary::GetTextAppearAlpha(0.0f, 0.0f, 0.04f), 1.0f);
    TestEqual(TEXT("Completed appear settles visible"),
        UTerUIEffectLibrary::GetTextAppearAlpha(0.2f, 0.2f, 0.04f), 1.0f);
    TestEqual(TEXT("Toggle blink can start hidden"),
        UTerUIEffectLibrary::GetToggleBlink(0.0f, 3, false), 0.0f);
    TestEqual(TEXT("Toggle blink changes on the half cycle"),
        UTerUIEffectLibrary::GetToggleBlink(0.5f, 1), 0.0f);
    TestTrue(TEXT("Pulse blink finishes at full opacity"),
        FMath::IsNearlyEqual(UTerUIEffectLibrary::GetBlinkPulse(1.0f), 1.0f));

    UCurveFloat* Curve = NewObject<UCurveFloat>();
    Curve->FloatCurve.AddKey(0.0f, 0.25f);
    Curve->FloatCurve.AddKey(1.0f, 0.75f);
    TestEqual(TEXT("Normalized scan progress pins its starting endpoint"),
        UTerUIEffectLibrary::EvaluateProgress(Curve, 0.0f), 0.0f);
    TestEqual(TEXT("Timed inventory progress preserves the authored starting curve value"),
        UTerUIEffectLibrary::EvaluateTimedProgress(Curve, 0.0f, 1.0f), 0.25f);
    TestEqual(TEXT("Timed completed progress pins its final endpoint"),
        UTerUIEffectLibrary::EvaluateTimedProgress(Curve, 1.0f, 1.0f), 1.0f);

    TArray<FVector2D> Points;
    UTerUIEffectLibrary::BuildLeaderLine(FVector2D(0, 0), FVector2D(100, 0), FVector2D(100, 100),
        0.25f, Points);
    TestTrue(TEXT("Leader draws from its target before the bend"), Points.Num() == 2
        && Points[0].Equals(FVector2D::ZeroVector) && Points.Last().Equals(FVector2D(50, 0)));
    UTerUIEffectLibrary::BuildLeaderLine(FVector2D(0, 0), FVector2D(100, 0), FVector2D(100, 100),
        0.75f, Points);
    TestTrue(TEXT("Leader continues along the second segment"),
        Points.Num() == 3 && Points.Last().Equals(FVector2D(100, 50)));
    UTerUIEffectLibrary::BuildLeaderLine(FVector2D::ZeroVector, FVector2D::ZeroVector,
        FVector2D::ZeroVector, 1.0f, Points);
    TestTrue(TEXT("Zero length leader has finite coordinates"), !Points.Last().ContainsNaN());
    UTerUIEffectLibrary::BuildBoxLeaderLine(FVector2D(0, 0), FVector2D(100, 40), FVector2D(140, 80),
        30.0f, 1.0f, Points);
    TestTrue(TEXT("Box leader from the left ends at the left side center"), Points.Num() == 3
        && Points[1].Equals(FVector2D(70, 60)) && Points.Last().Equals(FVector2D(100, 60)));
    UTerUIEffectLibrary::BuildBoxLeaderLine(FVector2D(300, 0), FVector2D(100, 40), FVector2D(140, 80),
        500.0f, 1.0f, Points);
    TestTrue(TEXT("Box leader from the right clamps the elbow to the start X"), Points.Num() == 3
        && Points[1].Equals(FVector2D(300, 60)) && Points.Last().Equals(FVector2D(140, 60)));

    for (int32 Corner = 0; Corner < 4; ++Corner)
    {
        for (float Erase : {0.0f, 0.25f, 0.75f})
        {
            UTerUIEffectLibrary::BuildCornerStroke(FVector2D::ZeroVector, FVector2D(100, 80),
                Corner, 10.0f, 1.0f, Erase, Points);
            double Length = 0.0;
            for (int32 Index = 1; Index < Points.Num(); ++Index)
            {
                Length += FVector2D::Distance(Points[Index - 1], Points[Index]);
            }
            TestTrue(TEXT("Clockwise erase retains the requested stroke length"),
                FMath::IsNearlyEqual(Length, 20.0 * (1.0 - Erase), 0.001));
        }
    }
    UTerUIEffectLibrary::BuildCornerStroke(FVector2D::ZeroVector, FVector2D(100, 80),
        0, 10.0f, 1.0f, 1.0f, Points);
    TestTrue(TEXT("Completed corner erase clears reused output"), Points.IsEmpty());

    FTerUICornerScanSettings Scan;
    Scan.DotDuration = 0.5f;
    Scan.GrowDuration = 0.7f;
    Scan.InnerExpandDuration = 0.7f;
    Scan.InnerBlinkDuration = 0.3f;
    Scan.InnerFadeDuration = 0.4f;
    TestTrue(TEXT("Inner expansion is clamped before the corner growth finishes"), FMath::IsNearlyEqual(
        UTerUIEffectLibrary::GetCornerScanInnerExpandDuration(Scan), 0.665f, 1.e-4f));
    TestTrue(TEXT("Corner scan appear ends after the inner dots fade"), FMath::IsNearlyEqual(
        UTerUIEffectLibrary::GetCornerScanAppearDuration(Scan), 0.5f + 0.665f + 0.3f + 0.4f, 1.e-4f));

    FTerUIInnerDotSettings Dots;
    Dots.ExpandDuration = 0.1f;
    Dots.BlinkDuration = 0.2f;
    Dots.FadeDuration = 0.1f;
    TestEqual(TEXT("Inner dots stay at initial radius before start"),
        UTerUIEffectLibrary::EvaluateInnerDots(-0.1f, Dots).Expansion, 0.0f);
    TestEqual(TEXT("Expansion ends before blink/fade finishes"),
        UTerUIEffectLibrary::EvaluateInnerDots(0.1f, Dots).Expansion, 1.0f);
    TestTrue(TEXT("Completed inner dots are invisible"),
        UTerUIEffectLibrary::EvaluateInnerDots(0.5f, Dots).Opacity <= UE_SMALL_NUMBER);
    UTerUIEffectLibrary::BuildDiamondDots(FVector2D(120, 60), Points);
    TestTrue(TEXT("Diamond dots can extend beyond the outer box"),
        Points.Num() == 4 && Points[1].Equals(FVector2D(120, 0)));
    return true;
}
#endif
