#include "Misc/AutomationTest.h"
#include "UI/TargetInfo/TerTargetCornerScanWidget.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerCornerTrackingTest, "Ter.UI.TargetInfo.TEST.CornerTracking",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerCornerTrackingTest::RunTest(const FString& Parameters)
{
    const FVector2D Origin = FVector2D::ZeroVector;
    const FVector2D Near = UTerTargetCornerScanWidget::TrackVector(Origin, FVector2D(10.0, 0.0),
        1000.0f, 0.016f, 10.0f, 80.0f, 35.0f, 0.0f);
    const FVector2D Far = UTerTargetCornerScanWidget::TrackVector(Origin, FVector2D(200.0, 0.0),
        1000.0f, 0.016f, 10.0f, 80.0f, 35.0f, 0.0f);
    TestTrue(TEXT("Larger error increases fractional catch-up speed"), Far.X / 200.0 > Near.X / 10.0);
    const FVector2D Scaled = UTerTargetCornerScanWidget::TrackVector(Origin, FVector2D(400.0, 0.0),
        2000.0f, 0.016f, 10.0f, 80.0f, 35.0f, 0.0f);
    TestTrue(TEXT("Same screen fraction has the same damping across resolutions"),
        Scaled.Equals(Far * 2.0, 0.0001));
    const FVector2D Capped = UTerTargetCornerScanWidget::TrackVector(Origin, FVector2D(1000.0, 0.0),
        1000.0f, 0.016f, 10.0f, 80.0f, 35.0f, 0.0f);
    TestTrue(TEXT("Distance gain respects speed cap"),
        FMath::IsNearlyEqual(Capped.X / 1000.0, 1.0 - FMath::Exp(-35.0 * 0.016), 0.000001));
    TestEqual(TEXT("Small motion remains inside dead zone"),
        UTerTargetCornerScanWidget::TrackVector(Origin, FVector2D(1.0, 0.0),
            1000.0f, 0.016f, 10.0f, 80.0f, 35.0f, 0.002f), Origin);
    TestEqual(TEXT("Paused time does not advance tracking"),
        UTerTargetCornerScanWidget::TrackVector(Origin, FVector2D(100.0, 0.0),
            1000.0f, 0.0f, 10.0f, 80.0f, 35.0f, 0.0f), Origin);

    UTerTargetCornerScanWidget* Marker = NewObject<UTerTargetCornerScanWidget>();
    Marker->bMarkerVisible = true;
    Marker->PositionDeadZone = Marker->SizeDeadZone = 0.0f;
    const FVector2D ViewSize(1000.0, 1000.0);
    const FBox2D First(FVector2D(100.0, 100.0), FVector2D(300.0, 300.0));
    const FBox2D Goal(FVector2D(100.0, 100.0), FVector2D(500.0, 500.0));
    Marker->UpdateTrackedBounds(First, ViewSize, 0.016f);
    TestEqual(TEXT("First display starts at target instead of flying from origin"), Marker->ScreenBounds.Min, First.Min);
    Marker->UpdateTrackedBounds(Goal, ViewSize, 0.016f);
    const FBox2D Display = Marker->ScreenBounds;
    TestTrue(TEXT("Center and size approach without snapping or overshoot"),
        Display.GetCenter().X > First.GetCenter().X && Display.GetCenter().X < Goal.GetCenter().X
        && Display.GetSize().X > First.GetSize().X && Display.GetSize().X < Goal.GetSize().X);
    Marker->UpdateTrackedBounds(Goal, ViewSize, 0.0f);
    TestEqual(TEXT("Paused frame preserves displayed bounds"), Marker->ScreenBounds.Min, Display.Min);
    Marker->UpdateTrackedBounds(FBox2D(Goal.Min * 2.0, Goal.Max * 2.0), ViewSize * 2.0, 0.0f);
    TestTrue(TEXT("Viewport resize preserves display ratios"),
        Marker->ScreenBounds.Min.Equals(Display.Min * 2.0));
    Marker->ResetTracking();
    Marker->UpdateTrackedBounds(Goal, ViewSize, 0.016f);
    TestEqual(TEXT("Target reset discards previous tracking history"), Marker->ScreenBounds.Max, Goal.Max);
    Marker->UpdateTrackedBounds(FBox2D(ForceInit), ViewSize, 0.016f);
    TestFalse(TEXT("Invalid target clears old display"), Marker->ScreenBounds.bIsValid);
    Marker->UpdateTrackedBounds(First, ViewSize, 0.016f);
    TestEqual(TEXT("Reacquisition starts at current target"), Marker->ScreenBounds.Min, First.Min);
    Marker->bDampedTracking = false;
    Marker->UpdateTrackedBounds(Goal, ViewSize, 0.016f);
    TestEqual(TEXT("Disabled damping keeps original immediate tracking"), Marker->ScreenBounds.Max, Goal.Max);
    return true;
}
#endif
