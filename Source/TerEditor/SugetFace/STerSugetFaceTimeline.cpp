#include "STerSugetFaceTimeline.h"

#include "Character/Suget/TerSugetFaceLibrary.h"
#include "DragAndDrop/DecoratedDragDropOp.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SWindow.h"

class FTerSugetPoseDrag final : public FDecoratedDragDropOp
{
public:
    DRAG_DROP_OPERATOR_TYPE(FTerSugetPoseDrag, FDecoratedDragDropOp)

    static TSharedRef<FTerSugetPoseDrag> New(FName Name)
    {
        TSharedRef<FTerSugetPoseDrag> Drag = MakeShared<FTerSugetPoseDrag>();
        Drag->PoseName = Name;
        Drag->DefaultHoverText = FText::FromName(Name);
        Drag->Construct();
        return Drag;
    }

    FName PoseName;
};

void STerSugetPoseTile::Construct(const FArguments& Args)
{
    PoseName = Args._PoseName;
    OnSelected = Args._OnSelected;
    SBorder::Construct(SBorder::FArguments().Padding(6)
        .BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
        [SNew(STextBlock).Text(FText::FromName(PoseName))]);
    SetToolTipText(FText::FromString(TEXT("클릭: 미리보기 / 드래그: 시간축에 포즈 배치")));
}

FReply STerSugetPoseTile::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
    OnSelected.ExecuteIfBound();
    return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
}

FReply STerSugetPoseTile::OnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event)
{
    return FReply::Handled().BeginDragDrop(FTerSugetPoseDrag::New(PoseName));
}

void STerSugetFaceTimeline::Construct(const FArguments& Args)
{
    Animation = Args._Animation;
    Position = Args._Position;
    OnChanged = Args._OnChanged;
    OnScrub = Args._OnScrub;
    SetToolTipText(FText::FromString(TEXT("포즈 드래그 배치 / 키 드래그 이동 / 우클릭 편집 / Delete 삭제")));
}

STerSugetFaceTimeline::~STerSugetFaceTimeline() = default;

FVector2D STerSugetFaceTimeline::ComputeDesiredSize(float Scale) const
{
    return FVector2D(600, 166);
}

// 눈 트랙은 40픽셀 높이이며, 첫 행은 시간 눈금, 마지막 행은 양쪽 동시 배치 영역이다.
int32 STerSugetFaceTimeline::TrackAt(float Y) const
{
    if (Y < 26 || Y >= 146) return INDEX_NONE;
    return FMath::FloorToInt((Y - 26) / 40);
}

float STerSugetFaceTimeline::TimeAt(const FGeometry& Geometry, float X) const
{
    UTerSugetFaceAnimation* Asset = Animation.Get();
    if (!Asset) return 0;
    const float Alpha = FMath::Clamp((X - 100) / FMath::Max(1.0f,
        static_cast<float>(Geometry.GetLocalSize().X) - 116), 0.0f, 1.0f);
    return Alpha * FMath::Max(0.001f, Asset->Duration);
}

int32 STerSugetFaceTimeline::HitKey(const FGeometry& Geometry,
    const FVector2D& Point, int32 Track) const
{
    UTerSugetFaceAnimation* Asset = Animation.Get();
    if (!Asset || Track < 0 || Track > 1) return INDEX_NONE;
    const TArray<FTerSugetFaceKey>& Keys = Track == 0 ? Asset->LeftKeys : Asset->RightKeys;
    const float Width = FMath::Max(1.0f, static_cast<float>(Geometry.GetLocalSize().X) - 116);
    for (int32 Index = Keys.Num() - 1; Index >= 0; --Index)
    {
        const float X = 100 + Keys[Index].Time / FMath::Max(0.001f, Asset->Duration) * Width;
        if (FMath::Abs(Point.X - X) <= 9) return Index;
    }
    return INDEX_NONE;
}

int32 STerSugetFaceTimeline::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry,
    const FSlateRect& CullingRect, FSlateWindowElementList& Elements, int32 Layer,
    const FWidgetStyle& Style, bool bEnabled) const
{
    const FSlateBrush* Brush = FAppStyle::GetBrush("WhiteBrush");
    const FSlateFontInfo Font = FAppStyle::GetFontStyle("SmallFont");
    const float Width = FMath::Max(1.0f, static_cast<float>(Geometry.GetLocalSize().X) - 116);
    UTerSugetFaceAnimation* Asset = Animation.Get();
    const float Duration = Asset ? FMath::Max(0.001f, Asset->Duration) : 1;
    static const TCHAR* Labels[] = {TEXT("왼쪽 눈"), TEXT("오른쪽 눈"), TEXT("양쪽 배치")};
    for (int32 Track = 0; Track < 3; ++Track)
    {
        const float Y = 26 + Track * 40;
        FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(
            FVector2D(Geometry.GetLocalSize().X, 38), FSlateLayoutTransform(FVector2D(0, Y))),
            Brush, ESlateDrawEffect::None, FLinearColor(0.045f, 0.06f, Track == 2 ? 0.09f : 0.06f));
        FSlateDrawElement::MakeText(Elements, Layer + 1, Geometry.ToPaintGeometry(
            FVector2D(94, 20), FSlateLayoutTransform(FVector2D(6, Y + 10))),
            Labels[Track], Font, ESlateDrawEffect::None, FLinearColor::White);
        if (!Asset || Track == 2) continue;
        const TArray<FTerSugetFaceKey>& Keys = Track == 0 ? Asset->LeftKeys : Asset->RightKeys;
        for (int32 Index = 0; Index < Keys.Num(); ++Index)
        {
            const FTerSugetFaceKey& Key = Keys[Index];
            const float X = 100 + FMath::Clamp(Key.Time / Duration, 0.0f, 1.0f) * Width;
            const bool bSelected = HasSelectedKey() && Track == SelectedTrack
                && Index == SelectedKey;
            FSlateDrawElement::MakeBox(Elements, Layer + 2, Geometry.ToPaintGeometry(
                FVector2D(12, 24), FSlateLayoutTransform(FVector2D(X - 6, Y + 7))), Brush,
                ESlateDrawEffect::None, bSelected ? FLinearColor(1, 0.65f, 0.1f)
                    : FLinearColor(0.1f, 0.7f, 0.85f));
            // 키 이름은 다음 키의 공간 안에서만 표시해 촘촘한 깜빡임 트랙도 겹치지 않게 한다.
            float LabelWidth = 100 + Width - X - 10;
            for (const FTerSugetFaceKey& Next : Keys)
            {
                if (Next.Time > Key.Time)
                {
                    LabelWidth = FMath::Min(LabelWidth,
                        (Next.Time - Key.Time) / Duration * Width - 18);
                }
            }
            if (LabelWidth > 28)
            {
                const FVector2D Start = Geometry.LocalToAbsolute(FVector2D(X + 9, Y));
                const FVector2D End = Geometry.LocalToAbsolute(
                    FVector2D(X + 9 + LabelWidth, Y + 38));
                Elements.PushClip(FSlateClippingZone(FSlateRect(Start.X, Start.Y, End.X, End.Y)));
                FSlateDrawElement::MakeText(Elements, Layer + 2, Geometry.ToPaintGeometry(
                    FVector2D(LabelWidth, 20), FSlateLayoutTransform(FVector2D(X + 9, Y + 10))),
                    Key.PoseName.IsNone() ? TEXT("기준") : Key.PoseName.ToString(), Font,
                    ESlateDrawEffect::None, FLinearColor::White);
                Elements.PopClip();
            }
        }
    }
    for (int32 Step = 0; Step <= 10; ++Step)
    {
        const float X = 100 + Width * Step / 10.0f;
        FSlateDrawElement::MakeLines(Elements, Layer + 1, Geometry.ToPaintGeometry(),
            {FVector2D(X, 22), FVector2D(X, 146)}, ESlateDrawEffect::None,
            FLinearColor(0.2f, 0.2f, 0.2f), false);
        FSlateDrawElement::MakeText(Elements, Layer + 1, Geometry.ToPaintGeometry(
            FVector2D(50, 20), FSlateLayoutTransform(FVector2D(X - 6, 2))),
            FString::Printf(TEXT("%.2f"), Duration * Step / 10), Font,
            ESlateDrawEffect::None, FLinearColor::White);
    }
    const float CursorX = 100 + FMath::Clamp(Position.Get() / Duration, 0.0f, 1.0f) * Width;
    FSlateDrawElement::MakeLines(Elements, Layer + 3, Geometry.ToPaintGeometry(),
        {FVector2D(CursorX, 22), FVector2D(CursorX, 146)}, ESlateDrawEffect::None,
        FLinearColor(1, 0.25f, 0.2f), false, 2);
    return Layer + 3;
}

bool STerSugetFaceTimeline::HasSelectedKey() const
{
    UTerSugetFaceAnimation* Asset = Animation.Get();
    if (!Asset || SelectedAnimation.Get() != Asset || SelectedTrack < 0 || SelectedTrack > 1)
    {
        return false;
    }
    return (SelectedTrack == 0 ? Asset->LeftKeys : Asset->RightKeys).IsValidIndex(SelectedKey);
}

void STerSugetFaceTimeline::BeginEdit(const FText& Label)
{
    UTerSugetFaceAnimation* Asset = Animation.Get();
    if (!Asset) return;
    Transaction = MakeUnique<FScopedTransaction>(Label);
    Asset->Modify();
}

void STerSugetFaceTimeline::FinishEdit()
{
    if (!Transaction) return;
    if (UTerSugetFaceAnimation* Asset = Animation.Get()) Asset->MarkPackageDirty();
    Transaction.Reset();
    OnChanged.ExecuteIfBound();
}

FReply STerSugetFaceTimeline::OnMouseButtonDown(const FGeometry& Geometry,
    const FPointerEvent& Event)
{
    if (!Animation.Get()) return FReply::Unhandled();
    const FVector2D Point = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
    SelectedTrack = TrackAt(Point.Y);
    SelectedKey = HitKey(Geometry, Point, SelectedTrack);
    SelectedAnimation = Animation.Get();
    if (Event.GetEffectingButton() == EKeys::RightMouseButton && HasSelectedKey())
    {
        ShowKeyMenu(Event);
        return FReply::Handled().SetUserFocus(SharedThis(this));
    }
    if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
    if (HasSelectedKey())
    {
        const TArray<FTerSugetFaceKey>& Keys = SelectedTrack == 0
            ? Animation.Get()->LeftKeys : Animation.Get()->RightKeys;
        DragOffset = Keys[SelectedKey].Time - TimeAt(Geometry, Point.X);
        bDragging = true;
        OnScrub.ExecuteIfBound(Keys[SelectedKey].Time);
    }
    else OnScrub.ExecuteIfBound(TimeAt(Geometry, Point.X));
    return FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this));
}



FReply STerSugetFaceTimeline::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (!HasMouseCapture()) return FReply::Unhandled();
    const FVector2D Point = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
    if (bDragging && HasSelectedKey())
    {
        UTerSugetFaceAnimation* Asset = Animation.Get();
        TArray<FTerSugetFaceKey>& Keys = SelectedTrack == 0 ? Asset->LeftKeys : Asset->RightKeys;
        const float Time = FMath::Clamp(TimeAt(Geometry, Point.X) + DragOffset,
            0.0f, Asset->Duration);
        if (!FMath::IsNearlyEqual(Keys[SelectedKey].Time, Time))
        {
            if (!Transaction) BeginEdit(FText::FromString(TEXT("Move Suget Face Key")));
            Keys[SelectedKey].Time = Time;
            OnScrub.ExecuteIfBound(Time);
        }
    }
    else OnScrub.ExecuteIfBound(TimeAt(Geometry, Point.X));
    return FReply::Handled();
}

FReply STerSugetFaceTimeline::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (!HasMouseCapture()) return FReply::Unhandled();
    bDragging = false;
    FinishEdit();
    return FReply::Handled().ReleaseMouseCapture();
}

void STerSugetFaceTimeline::OnMouseCaptureLost(const FCaptureLostEvent& Event)
{
    bDragging = false;
    FinishEdit();
    SLeafWidget::OnMouseCaptureLost(Event);
}

FReply STerSugetFaceTimeline::OnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event)
{
    TSharedPtr<FTerSugetPoseDrag> Drag = Event.GetOperationAs<FTerSugetPoseDrag>();
    UTerSugetFaceAnimation* Asset = Animation.Get();
    const int32 Track = TrackAt(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()).Y);
    if (!Drag || !Asset || !Asset->Library || !Asset->Library->Poses.Contains(Drag->PoseName)
        || Track == INDEX_NONE) return FReply::Unhandled();
    return FReply::Handled();
}

// 양쪽 배치는 같은 시각의 독립 키 두 개를 만든다. 이후 이동과 편집은 각각 가능하다.
FReply STerSugetFaceTimeline::OnDrop(const FGeometry& Geometry, const FDragDropEvent& Event)
{
    if (!OnDragOver(Geometry, Event).IsEventHandled()) return FReply::Unhandled();
    UTerSugetFaceAnimation* Asset = Animation.Get();
    const FVector2D Point = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
    const int32 Track = TrackAt(Point.Y);
    const FName Name = Event.GetOperationAs<FTerSugetPoseDrag>()->PoseName;
    FTerSugetFaceKey Key;
    Key.Time = TimeAt(Geometry, Point.X);
    Key.PoseName = Name;
    BeginEdit(FText::FromString(TEXT("Place Suget Face Pose")));
    if (Track == 0 || Track == 2) Asset->LeftKeys.Add(Key);
    if (Track == 1 || Track == 2) Asset->RightKeys.Add(Key);
    SelectedTrack = Track == 1 ? 1 : 0;
    SelectedKey = (SelectedTrack == 0 ? Asset->LeftKeys : Asset->RightKeys).Num() - 1;
    SelectedAnimation = Asset;
    FinishEdit();
    OnScrub.ExecuteIfBound(Key.Time);
    return FReply::Handled().SetUserFocus(SharedThis(this));
}

void STerSugetFaceTimeline::DeleteSelected()
{
    if (!HasSelectedKey()) return;
    BeginEdit(FText::FromString(TEXT("Delete Suget Face Key")));
    UTerSugetFaceAnimation* Asset = Animation.Get();
    (SelectedTrack == 0 ? Asset->LeftKeys : Asset->RightKeys).RemoveAt(SelectedKey);
    SelectedKey = INDEX_NONE;
    FinishEdit();
}

FReply STerSugetFaceTimeline::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    if (Event.GetKey() != EKeys::Delete || !HasSelectedKey()) return FReply::Unhandled();
    DeleteSelected();
    return FReply::Handled();
}

void STerSugetFaceTimeline::SetSelectedPose(FName Name)
{
    if (!HasSelectedKey()) return;
    BeginEdit(FText::FromString(TEXT("Change Suget Face Key Pose")));
    UTerSugetFaceAnimation* Asset = Animation.Get();
    (SelectedTrack == 0 ? Asset->LeftKeys : Asset->RightKeys)[SelectedKey].PoseName = Name;
    FinishEdit();
}

void STerSugetFaceTimeline::SetSelectedBlend(ETerSugetFaceBlend Blend)
{
    if (!HasSelectedKey()) return;
    BeginEdit(FText::FromString(TEXT("Change Suget Face Key Blend")));
    UTerSugetFaceAnimation* Asset = Animation.Get();
    (SelectedTrack == 0 ? Asset->LeftKeys : Asset->RightKeys)[SelectedKey].Blend = Blend;
    FinishEdit();
}

void STerSugetFaceTimeline::ShowKeyMenu(const FPointerEvent& Event)
{
    FMenuBuilder Menu(true, nullptr);
    Menu.BeginSection("Pose", FText::FromString(TEXT("포즈 변경")));
    for (const FString& Name : Animation.Get()->GetPoseNames())
    {
        Menu.AddMenuEntry(FText::FromString(Name), FText::GetEmpty(), FSlateIcon(),
            FUIAction(FExecuteAction::CreateSP(this, &STerSugetFaceTimeline::SetSelectedPose,
                FName(*Name))));
    }
    Menu.EndSection();
    Menu.BeginSection("Blend", FText::FromString(TEXT("다음 키까지 보간")));
    static const TCHAR* Labels[] = {TEXT("Smooth"), TEXT("Linear"), TEXT("Hold")};
    for (int32 Index = 0; Index < 3; ++Index)
    {
        Menu.AddMenuEntry(FText::FromString(Labels[Index]), FText::GetEmpty(), FSlateIcon(),
            FUIAction(FExecuteAction::CreateSP(this, &STerSugetFaceTimeline::SetSelectedBlend,
                static_cast<ETerSugetFaceBlend>(Index))));
    }
    Menu.EndSection();
    Menu.AddMenuEntry(FText::FromString(TEXT("키 삭제")), FText::GetEmpty(), FSlateIcon(),
        FUIAction(FExecuteAction::CreateSP(this, &STerSugetFaceTimeline::DeleteSelected)));
    FSlateApplication::Get().PushMenu(SharedThis(this), FWidgetPath(), Menu.MakeWidget(),
        Event.GetScreenSpacePosition(),
        FPopupTransitionEffect(FPopupTransitionEffect::ContextMenu));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetTimelineTest, "Ter.SugetFace.TimelineEditing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// 실제 Slate 드롭 이벤트로 좌우/양쪽 배치와 시간 경계, 삭제, 잘못된 포즈 거부를 확인한다.
bool FTerSugetTimelineTest::RunTest(const FString& Parameters)
{
    UTerSugetFaceLibrary* Library = NewObject<UTerSugetFaceLibrary>();
    Library->Poses.Add(TEXT("TestPose"), FTerSugetFacePreset());
    UTerSugetFaceAnimation* Asset = NewObject<UTerSugetFaceAnimation>();
    Asset->Library = Library;
    Asset->Duration = 2;
    TSharedRef<STerSugetFaceTimeline> Timeline = SNew(STerSugetFaceTimeline).Animation(Asset);
    const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(616, 166), FSlateLayoutTransform());
    const TSet<FKey> Buttons;
    const FModifierKeysState Modifiers;
    const FPointerEvent BothPointer(0, FVector2D(350, 126), FVector2D(350, 126),
        Buttons, EKeys::LeftMouseButton, 0, Modifiers);
    const FDragDropEvent BothDrop(BothPointer, FTerSugetPoseDrag::New(TEXT("TestPose")));
    TestTrue(TEXT("Both drop handled"), Timeline->OnDrop(Geometry, BothDrop).IsEventHandled());
    TestEqual(TEXT("Left key added"), Asset->LeftKeys.Num(), 1);
    TestEqual(TEXT("Right key added"), Asset->RightKeys.Num(), 1);
    TestEqual(TEXT("Pixel mapped to seconds"), Asset->LeftKeys[0].Time, 1.0f);
    const FPointerEvent RightPointer(0, FVector2D(616, 86), FVector2D(616, 86),
        Buttons, EKeys::LeftMouseButton, 0, Modifiers);
    const FDragDropEvent RightDrop(RightPointer, FTerSugetPoseDrag::New(TEXT("TestPose")));
    Timeline->OnDrop(Geometry, RightDrop);
    TestEqual(TEXT("Right only keeps left"), Asset->LeftKeys.Num(), 1);
    TestEqual(TEXT("Time clamped to duration"), Asset->RightKeys[1].Time, 2.0f);
    const FKeyEvent DeleteEvent(EKeys::Delete, Modifiers, 0, false, 0, 0);
    Timeline->OnKeyDown(Geometry, DeleteEvent);
    TestEqual(TEXT("Delete selected right key"), Asset->RightKeys.Num(), 1);
    const FPointerEvent LeftPointer(0, FVector2D(100, 46), FVector2D(100, 46),
        Buttons, EKeys::LeftMouseButton, 0, Modifiers);
    const FDragDropEvent LeftDrop(LeftPointer, FTerSugetPoseDrag::New(TEXT("TestPose")));
    Timeline->OnDrop(Geometry, LeftDrop);
    TestEqual(TEXT("Left only keeps right"), Asset->RightKeys.Num(), 1);
    TestEqual(TEXT("Start time"), Asset->LeftKeys[1].Time, 0.0f);
    Timeline->SetSelectedPose(NAME_None);
    Timeline->SetSelectedBlend(ETerSugetFaceBlend::Hold);
    TestTrue(TEXT("Change pose"), Asset->LeftKeys[1].PoseName.IsNone());
    TestTrue(TEXT("Change blend"), Asset->LeftKeys[1].Blend == ETerSugetFaceBlend::Hold);
    Timeline->OnKeyDown(Geometry, DeleteEvent);
    const FDragDropEvent InvalidDrop(BothPointer, FTerSugetPoseDrag::New(TEXT("Missing")));
    TestFalse(TEXT("Unknown pose refused"),
        Timeline->OnDrop(Geometry, InvalidDrop).IsEventHandled());
    TestEqual(TEXT("Unknown pose makes no edits"), Asset->LeftKeys.Num(), 1);

    // 숨긴 테스트 창에서 실제 Slate 캡처를 적용해 이동과 캡처 해제까지 검증한다.
    FSlateApplication& Slate = FSlateApplication::Get();
    TSharedRef<SWindow> Window = SNew(SWindow).ClientSize(FVector2D(616, 166))[Timeline];
    Slate.AddWindow(Window, false);
    FWidgetPath Path;
    if (TestTrue(TEXT("Timeline widget path"),
        Slate.GeneratePathToWidgetUnchecked(Timeline, Path, EVisibility::All)))
    {
        const FPointerEvent Down(0, FVector2D(350, 46), FVector2D(350, 46),
            {EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0, Modifiers);
        const FReply DownReply = Timeline->OnMouseButtonDown(Geometry, Down);
        Slate.ProcessReply(Path, DownReply, &Path, &Down);
        TestTrue(TEXT("Key captures mouse"), Timeline->HasMouseCapture());
        const FPointerEvent Move(0, FVector2D(475, 46), FVector2D(350, 46),
            {EKeys::LeftMouseButton}, FKey(), 0, Modifiers);
        Timeline->OnMouseMove(Geometry, Move);
        TestEqual(TEXT("Dragged key time"), Asset->LeftKeys[0].Time, 1.5f);
        TestEqual(TEXT("Dragging left preserves right"), Asset->RightKeys[0].Time, 1.0f);
        const FReply UpReply = Timeline->OnMouseButtonUp(Geometry, Move);
        Slate.ProcessReply(Path, UpReply, &Path, &Move);
        TestFalse(TEXT("Drag transaction closed"), Timeline->Transaction.IsValid());
        TestFalse(TEXT("Mouse released"), Timeline->HasMouseCapture());
    }
    Slate.RequestDestroyWindow(Window);
    return true;
}
#endif
