#include "STerSugetFaceContourCanvas.h"

#include "Character/Suget/TerSugetEyeContour.h"
#include "Character/Suget/TerSugetFaceLibrary.h"
#include "Editor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElements.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "UObject/GCObject.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/SLeafWidget.h"

class STerSugetContourCanvas final : public SLeafWidget, public FGCObject
{
  public:
    SLATE_BEGIN_ARGS(STerSugetContourCanvas) {}
    SLATE_END_ARGS()
    void Construct(const FArguments& Args) { Brush.DrawAs = ESlateBrushDrawType::Image; }
    void SetContour(UTerSugetEyeContour* Asset)
    {
        Transaction.Reset();
        Contour = Asset;
        Selected = INDEX_NONE;
        SelectedPoints.Empty();
        bBoxSelecting = false;
        Material = Asset && Asset->PreviewMaterial
            ? UMaterialInstanceDynamic::Create(Asset->PreviewMaterial, GetTransientPackage())
            : nullptr;
        Brush.SetResourceObject(Material);
        UpdateMaterial();
    }
    FSimpleDelegate OnEdited;
    void EditPose(UTerSugetFaceLibrary* Library, FName Name, bool bRight)
    {
        // 선택 눈의 작업 복사본을 만들고 변경 때만 같은 라이브러리 포즈에 되돌려 쓴다.
        Owner = Library;
        PoseName = Name;
        bRightEye = bRight;
        UTerSugetEyeContour* Copy
            = NewObject<UTerSugetEyeContour>(GetTransientPackage(), NAME_None, RF_Transactional);
        Copy->Points.Empty();
        if (Library)
        {
            Copy->PreviewMaterial = Library->ContourPreviewMaterial;
            if (const FTerSugetFacePreset* Pose = Library->Poses.Find(Name))
            {
                Copy->Points = (bRight ? Pose->RightEye : Pose->LeftEye).ContourPoints;
            }
        }
        SetContour(Copy);
    }
    void PreviewEye(UMaterialInterface* Parent, const FTerSugetEyeSettings& Eye)
    {
        // 재생 미리보기는 저장 대상 Owner를 해제하여 원본 포즈에 쓰지 않는다.
        Owner = nullptr;
        if (!Contour) SetContour(NewObject<UTerSugetEyeContour>());
        Contour->PreviewMaterial = Parent;
        Contour->Points = Eye.ContourPoints;
        UpdateMaterial();
    }
    void UpdateMaterial()
    {
        if (Contour
            && ((!Material && Contour->PreviewMaterial)
                || (Material && Material->Parent != Contour->PreviewMaterial)))
        {
            Material = Contour->PreviewMaterial
                ? UMaterialInstanceDynamic::Create(Contour->PreviewMaterial, GetTransientPackage())
                : nullptr;
            Brush.SetResourceObject(Material);
        }
        if (!Material || !Contour || !Contour->IsValidContour()) return;
        // 점과 상대 핸들을 따로 전달한다. 같은 번호의 대응을 유지한다.
        for (int32 Index = 0; Index < Contour->PointCount; ++Index)
        {
            const FTerSugetContourPoint& Point = Contour->Points[Index];
            Material->SetVectorParameterValue(*FString::Printf(TEXT("Point%d"), Index),
                FLinearColor(
                    Point.Position.X, Point.Position.Y, Point.Incoming.X, Point.Incoming.Y));
            Material->SetVectorParameterValue(*FString::Printf(TEXT("Handle%d"), Index),
                FLinearColor(Point.Outgoing.X, Point.Outgoing.Y, 0, 0));
        }
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    bool bDrawControls = true;
    UTerSugetEyeContour* GetContour() const { return Contour; }
    void MirrorEye()
    {
        // 현재 선택한 눈이 원천이다. 얼굴 중앙 반사와 같은 방향으로 반대 눈 윤곽을 만든다.
        if (!Owner || !Contour || !Contour->IsValidContour()) return;
        FTerSugetFacePreset* Pose = Owner->Poses.Find(PoseName);
        if (!Pose) return;
        const FScopedTransaction Change(FText::FromString(TEXT("Mirror Suget Eye Contour")));
        Owner->Modify();
        TArray<FTerSugetContourPoint>& Target
            = (bRightEye ? Pose->LeftEye : Pose->RightEye).ContourPoints;
        Target.SetNum(Contour->PointCount);
        // 반사 후 순서를 뒤집고 핸들을 교환하여 같은 번호의 상하좌우 역할을 보존한다.
        for (int32 Index = 0; Index < Contour->PointCount; ++Index)
        {
            const FTerSugetContourPoint& Source
                = Contour->Points[(Contour->PointCount - Index) % Contour->PointCount];
            Target[Index] = Source;
            Target[Index].Position.X = 1.0 - Source.Position.X;
            Target[Index].Incoming = FVector2D(-Source.Outgoing.X, Source.Outgoing.Y);
            Target[Index].Outgoing = FVector2D(-Source.Incoming.X, Source.Incoming.Y);
        }
        Owner->MarkPackageDirty();
        OnEdited.ExecuteIfBound();
    }
    FText SelectionText() const
    {
        if (!Contour || !Contour->IsValidContour())
            return FText::FromString(TEXT("8점 에셋을 선택하세요."));
        if (!Material) return FText::FromString(TEXT("UI 윤곽 머티리얼을 지정하세요."));
        if (SelectedPoints.Num() > 1)
        {
            return FText::FromString(
                FString::Printf(TEXT("선택 %d점: 함께 드래그"), SelectedPoints.Num()));
        }
        return Selected == INDEX_NONE
            ? FText::FromString(TEXT("빈 곳 드래그: 영역 선택 / Shift: 추가 선택"))
            : FText::FromString(FString::Printf(TEXT("선택 점: %d / 8"), Selected));
    }
    ECheckBoxState SmoothState() const
    {
        return Contour && Contour->Points.IsValidIndex(Selected)
                && Contour->Points[Selected].bSmooth
            ? ECheckBoxState::Checked
            : ECheckBoxState::Unchecked;
    }
    void SetSmooth(ECheckBoxState State)
    {
        // 핸들 연결 변경도 Undo 대상이다. 점 위치와 나머지 눈의 윤곽은 그대로 유지한다.
        if (!Contour || !Contour->Points.IsValidIndex(Selected)) return;
        const FScopedTransaction Change(FText::FromString(TEXT("Set Suget Contour Point Type")));
        Contour->Modify();
        if (Owner) Owner->Modify();
        FTerSugetContourPoint& Point = Contour->Points[Selected];
        Point.bSmooth = State == ECheckBoxState::Checked;
        if (Point.bSmooth) Point.Incoming = -Point.Outgoing;
        Contour->MarkPackageDirty();
        StorePose();
        UpdateMaterial();
    }
    virtual void AddReferencedObjects(FReferenceCollector& Collector) override
    {
        Collector.AddReferencedObject(Contour);
        Collector.AddReferencedObject(Material);
        Collector.AddReferencedObject(Owner);
    }
    virtual FString GetReferencerName() const override { return TEXT("SugetContourCanvas"); }
    virtual FVector2D ComputeDesiredSize(float Scale) const override { return FVector2D(600, 600); }

    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style,
        bool bEnabled) const override
    {
        const float Size = FMath::Min(Geometry.GetLocalSize().X, Geometry.GetLocalSize().Y);
        const FVector2D Origin = (Geometry.GetLocalSize() - FVector2D(Size)) * 0.5;
        FSlateDrawElement::MakeBox(Elements, Layer,
            Geometry.ToPaintGeometry(FVector2D(Size), FSlateLayoutTransform(Origin)),
            Material && Contour && Contour->IsValidContour() ? &Brush
                                                             : FAppStyle::GetBrush("WhiteBrush"),
            ESlateDrawEffect::None,
            Material && Contour && Contour->IsValidContour() ? FLinearColor::White
                                                             : FLinearColor(0.01f, 0.01f, 0.02f));
        if (!Contour || !Contour->IsValidContour()) return Layer + 1;
        if (!bDrawControls) return Layer + 1;
        TArray<FVector2D> Outline;
        for (int32 Index = 0; Index < Contour->PointCount; ++Index)
        {
            for (int32 Step = 0; Step < 16; ++Step)
            {
                Outline.Add(Origin + Contour->EvaluateSegment(Index, Step / 16.0f) * Size);
            }
        }
        const FVector2D FirstPoint = Outline[0];
        Outline.Add(FirstPoint);
        FSlateDrawElement::MakeLines(Elements, Layer + 1, Geometry.ToPaintGeometry(), Outline,
            ESlateDrawEffect::None, FLinearColor(0.2f, 0.8f, 1), true, 1);
        for (int32 Index = 0; Index < Contour->PointCount; ++Index)
        {
            const FTerSugetContourPoint& Point = Contour->Points[Index];
            const FVector2D Center = Origin + Point.Position * Size;
            const FVector2D In = Center + Point.Incoming * Size;
            const FVector2D Out = Center + Point.Outgoing * Size;
            FSlateDrawElement::MakeLines(Elements, Layer + 2, Geometry.ToPaintGeometry(),
                TArray<FVector2D>{In, Center, Out}, ESlateDrawEffect::None,
                FLinearColor(0.9f, 0.6f, 0.2f), true, 1);
            DrawPoint(Elements, Geometry, Layer + 3, In, 6, FLinearColor(1, 0.6f, 0.1f));
            DrawPoint(Elements, Geometry, Layer + 3, Out, 6, FLinearColor(1, 0.6f, 0.1f));
            DrawPoint(Elements, Geometry, Layer + 4, Center, 10,
                SelectedPoints.Contains(Index) || Index == Selected ? FLinearColor::Yellow
                                                                    : FLinearColor::White);
            FSlateDrawElement::MakeText(Elements, Layer + 5,
                Geometry.ToPaintGeometry(
                    FVector2D(20, 16), FSlateLayoutTransform(Center + FVector2D(8, 5))),
                FString::FromInt(Index), FAppStyle::GetFontStyle("SmallFont"),
                ESlateDrawEffect::None, FLinearColor::White);
        }
        if (bBoxSelecting)
        {
            const FVector2D A = Origin + BoxStart * Size;
            const FVector2D B = Origin + BoxEnd * Size;
            FSlateDrawElement::MakeLines(Elements, Layer + 6, Geometry.ToPaintGeometry(),
                TArray<FVector2D>{A, FVector2D(B.X, A.Y), B, FVector2D(A.X, B.Y), A},
                ESlateDrawEffect::None, FLinearColor::Yellow, true, 1);
        }
        return Layer + 7;
    }
    virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !bDrawControls || !Contour
            || !Contour->IsValidContour())
            return FReply::Unhandled();
        const float Size = FMath::Min(Geometry.GetLocalSize().X, Geometry.GetLocalSize().Y);
        const FVector2D Mouse = ToUV(Geometry, Event);
        double Best = FMath::Square(12.0 / FMath::Max(1.0f, Size));
        Selected = INDEX_NONE;
        for (int32 Index = 0; Index < Contour->PointCount; ++Index)
        {
            const FTerSugetContourPoint& Point = Contour->Points[Index];
            const FVector2D Locations[] = {
                Point.Position, Point.Position + Point.Incoming, Point.Position + Point.Outgoing};
            for (int32 Handle = 0; Handle < 3; ++Handle)
            {
                const double Distance = FVector2D::DistSquared(Mouse, Locations[Handle]);
                if (Distance >= Best) continue;
                Best = Distance;
                Selected = Index;
                DragPart = Handle;
                GrabOffset = Locations[Handle] - Mouse;
            }
        }
        if (Selected == INDEX_NONE)
        {
            // 빈 공간 드래그는 선택만 바꾼다. 포즈 수정/Undo는 이동을 시작할 때 기록한다.
            BoxStart = BoxEnd = Mouse;
            BoxSelection = Event.IsShiftDown() ? SelectedPoints : TSet<int32>();
            SelectedPoints = BoxSelection;
            bBoxSelecting = true;
            Invalidate(EInvalidateWidgetReason::Paint);
            return FReply::Handled().CaptureMouse(SharedThis(this));
        }
        if (DragPart != 0 || (!Event.IsShiftDown() && !SelectedPoints.Contains(Selected)))
        {
            SelectedPoints.Empty();
        }
        SelectedPoints.Add(Selected);
        Transaction = MakeUnique<FScopedTransaction>(FText::FromString(TEXT("Move Suget Contour")));
        Contour->Modify();
        if (Owner) Owner->Modify();
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }
    virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        if (!HasMouseCapture() || !Contour || !Contour->IsValidContour())
            return FReply::Unhandled();
        if (bBoxSelecting)
            SelectInBox(ToUV(Geometry, Event));
        else if (Contour->Points.IsValidIndex(Selected))
        {
            MoveSelectedTo(ToUV(Geometry, Event) + GrabOffset);
        }
        return FReply::Handled();
    }
    virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override
    {
        if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture())
            return FReply::Unhandled();
        if (bBoxSelecting) SelectInBox(ToUV(Geometry, Event));
        bBoxSelecting = false;
        Transaction.Reset();
        Invalidate(EInvalidateWidgetReason::Paint);
        return FReply::Handled().ReleaseMouseCapture();
    }
    virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override
    {
        bBoxSelecting = false;
        Transaction.Reset();
        Invalidate(EInvalidateWidgetReason::Paint);
    }

  private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FTerSugetContourEditingTest;
#endif
    // 점 번호와 상대 핸들은 유지하고 사각형 안의 앵커만 선택한다.
    void SelectInBox(FVector2D End)
    {
        BoxEnd = End;
        SelectedPoints = BoxSelection;
        const FVector2D Min(FMath::Min(BoxStart.X, End.X), FMath::Min(BoxStart.Y, End.Y));
        const FVector2D Max(FMath::Max(BoxStart.X, End.X), FMath::Max(BoxStart.Y, End.Y));
        for (int32 Index = 0; Index < Contour->PointCount; ++Index)
        {
            const FVector2D Position = Contour->Points[Index].Position;
            if (Position.X >= Min.X && Position.X <= Max.X && Position.Y >= Min.Y
                && Position.Y <= Max.Y)
                SelectedPoints.Add(Index);
        }
        Selected = SelectedPoints.IsEmpty() ? INDEX_NONE : *SelectedPoints.CreateConstIterator();
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    void MoveSelectedTo(FVector2D Value)
    {
        FTerSugetContourPoint& Point = Contour->Points[Selected];
        if (DragPart == 0)
        {
            // 모든 선택점에 같은 이동량을 적용하여 윤곽과 상대 핸들 모양을 보존한다.
            const FVector2D Delta = Value - Point.Position;
            for (int32 Index : SelectedPoints)
            {
                if (Index != Selected) Contour->Points[Index].Position += Delta;
            }
            Point.Position = Value;
        }
        else
        {
            FVector2D& Handle = DragPart == 1 ? Point.Incoming : Point.Outgoing;
            Handle = Value - Point.Position;
            if (Point.bSmooth)
            {
                (DragPart == 1 ? Point.Outgoing : Point.Incoming) = -Handle;
            }
        }
        Contour->MarkPackageDirty();
        StorePose();
        UpdateMaterial();
    }
    // 배열 포인터를 보관하지 않는다. 포즈 추가/Undo로 TMap이 재배치돼도 이름으로 다시 찾는다.
    void StorePose()
    {
        if (!Owner) return;
        FTerSugetFacePreset* Pose = Owner->Poses.Find(PoseName);
        if (!Pose) return;
        (bRightEye ? Pose->RightEye : Pose->LeftEye).ContourPoints = Contour->Points;
        Owner->MarkPackageDirty();
        OnEdited.ExecuteIfBound();
    }
    static FVector2D ToUV(const FGeometry& Geometry, const FPointerEvent& Event)
    {
        const float Size
            = FMath::Max(1.0f, FMath::Min(Geometry.GetLocalSize().X, Geometry.GetLocalSize().Y));
        const FVector2D Origin = (Geometry.GetLocalSize() - FVector2D(Size)) * 0.5;
        return (Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()) - Origin) / Size;
    }
    static void DrawPoint(FSlateWindowElementList& Elements, const FGeometry& Geometry, int32 Layer,
        FVector2D Position, float Size, FLinearColor Color)
    {
        FSlateDrawElement::MakeBox(Elements, Layer,
            Geometry.ToPaintGeometry(
                FVector2D(Size), FSlateLayoutTransform(Position - FVector2D(Size * 0.5))),
            FAppStyle::GetBrush("WhiteBrush"), ESlateDrawEffect::None, Color);
    }
    TObjectPtr<UTerSugetEyeContour> Contour;
    TObjectPtr<UMaterialInstanceDynamic> Material;
    TObjectPtr<UTerSugetFaceLibrary> Owner;
    FName PoseName;
    bool bRightEye = false;
    FSlateBrush Brush;
    int32 Selected = INDEX_NONE;
    TSet<int32> SelectedPoints;
    TSet<int32> BoxSelection;
    bool bBoxSelecting = false;
    FVector2D BoxStart;
    FVector2D BoxEnd;
    int32 DragPart = 0;
    FVector2D GrabOffset;
    TUniquePtr<FScopedTransaction> Transaction;
};

TSharedRef<SWidget> CreateTerSugetContourCanvas(FSimpleDelegate OnEdited, bool bControls)
{
    TSharedRef<STerSugetContourCanvas> Canvas = SNew(STerSugetContourCanvas);
    Canvas->OnEdited = OnEdited;
    Canvas->bDrawControls = bControls;
    return Canvas;
}

void EditTerSugetContourPose(
    const TSharedPtr<SWidget>& Canvas, UTerSugetFaceLibrary* Library, FName Pose, bool bRight)
{
    StaticCastSharedPtr<STerSugetContourCanvas>(Canvas)->EditPose(Library, Pose, bRight);
}

void PreviewTerSugetContourEye(const TSharedPtr<SWidget>& Canvas, UMaterialInterface* Material,
    const FTerSugetEyeSettings& Eye)
{
    StaticCastSharedPtr<STerSugetContourCanvas>(Canvas)->PreviewEye(Material, Eye);
}

ECheckBoxState TerSugetContourSmoothState(const TSharedPtr<SWidget>& Canvas)
{
    return StaticCastSharedPtr<STerSugetContourCanvas>(Canvas)->SmoothState();
}

void SetTerSugetContourSmooth(const TSharedPtr<SWidget>& Canvas, ECheckBoxState State)
{
    StaticCastSharedPtr<STerSugetContourCanvas>(Canvas)->SetSmooth(State);
}

void MirrorTerSugetContourEye(const TSharedPtr<SWidget>& Canvas)
{
    StaticCastSharedPtr<STerSugetContourCanvas>(Canvas)->MirrorEye();
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetContourEditingTest, "Ter.SugetFace.ContourEditing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSugetContourEditingTest::RunTest(const FString& Parameters)
{
    UTerSugetEyeContour* Asset
        = NewObject<UTerSugetEyeContour>(GetTransientPackage(), NAME_None, RF_Transactional);
    Asset->PreviewMaterial = LoadObject<UMaterialInterface>(
        nullptr, TEXT("/Game/Ter/Character/Suget/Face/Contour/M_SugetContourPreview"));
    if (!TestNotNull(TEXT("Contour preview material"), Asset->PreviewMaterial.Get())) return false;
    TSharedRef<STerSugetContourCanvas> Canvas = SNew(STerSugetContourCanvas);
    Canvas->SetContour(Asset);
    Canvas->Selected = 2;
    Canvas->DragPart = 0;
    const FVector2D Initial = Asset->Points[2].Position;
    const FVector2D OriginalHandle = Asset->Points[2].Outgoing;
    {
        const FScopedTransaction Move(FText::FromString(TEXT("Test Suget Contour Drag")));
        Asset->Modify();
        Canvas->MoveSelectedTo(Initial + FVector2D(0.08, 0.02));
    }
    TestTrue(TEXT("Anchor moves and preserves relative handles"),
        Asset->Points[2].Outgoing.Equals(OriginalHandle));
    TestTrue(TEXT("Changed anchor reaches shader"),
        FMath::IsNearlyEqual(Canvas->Material->K2_GetVectorParameterValue(TEXT("Point2")).R,
            static_cast<float>(Initial.X + 0.08), 0.0001f));
    GEditor->UndoTransaction();
    Canvas->UpdateMaterial();
    TestTrue(TEXT("Undo restores anchor"), Asset->Points[2].Position.Equals(Initial));
    GEditor->RedoTransaction();
    Canvas->UpdateMaterial();
    TestTrue(TEXT("Redo restores anchor"),
        Asset->Points[2].Position.Equals(Initial + FVector2D(0.08, 0.02)));
    Canvas->DragPart = 2;
    Canvas->MoveSelectedTo(Asset->Points[2].Position + FVector2D(0.05, 0.03));
    TestTrue(TEXT("Smooth handles remain mirrored"),
        Asset->Points[2].Incoming.Equals(-Asset->Points[2].Outgoing));
    Canvas->SetSmooth(ECheckBoxState::Unchecked);
    const FVector2D Incoming = Asset->Points[2].Incoming;
    Canvas->MoveSelectedTo(Asset->Points[2].Position + FVector2D(0.09, 0.07));
    TestTrue(TEXT("Corner handle moves independently"), Asset->Points[2].Incoming.Equals(Incoming));
    TestEqual(TEXT("Editing never adds or removes points"), Asset->Points.Num(), Asset->PointCount);
    UTerSugetFaceLibrary* Library
        = NewObject<UTerSugetFaceLibrary>(GetTransientPackage(), NAME_None, RF_Transactional);
    FTerSugetFacePreset Pose;
    Pose.LeftEye.ContourPoints = Asset->Points;
    Pose.RightEye.ContourPoints = Asset->Points;
    Library->Poses.Add(TEXT("Edited"), Pose);
    Canvas->EditPose(Library, TEXT("Edited"), true);
    Canvas->Selected = 0;
    Canvas->DragPart = 0;
    const FVector2D RightBefore = Pose.RightEye.ContourPoints[0].Position;
    {
        const FScopedTransaction Move(FText::FromString(TEXT("Test Suget Library Contour")));
        Library->Modify();
        Canvas->MoveSelectedTo(RightBefore + FVector2D(0.03, 0.05));
    }
    TestTrue(TEXT("Edit writes selected library eye"),
        Library->Poses[TEXT("Edited")].RightEye.ContourPoints[0].Position.Equals(
            RightBefore + FVector2D(0.03, 0.05)));
    TestTrue(TEXT("Other eye remains unchanged"),
        Library->Poses[TEXT("Edited")].LeftEye.ContourPoints[0].Position.Equals(
            Pose.LeftEye.ContourPoints[0].Position));
    GEditor->UndoTransaction();
    Canvas->EditPose(Library, TEXT("Edited"), true);
    TestTrue(TEXT("Undo restores stored pose and edit buffer"),
        Canvas->Contour->Points[0].Position.Equals(RightBefore));
    GEditor->RedoTransaction();
    Canvas->EditPose(Library, TEXT("Edited"), true);
    TestTrue(TEXT("Redo restores stored pose and edit buffer"),
        Canvas->Contour->Points[0].Position.Equals(RightBefore + FVector2D(0.03, 0.05)));
    Canvas->BoxStart = FVector2D(1, 1);
    Canvas->SelectInBox(FVector2D::ZeroVector);
    TestEqual(TEXT("Reverse box selects all eight anchors"), Canvas->SelectedPoints.Num(), 8);
    Canvas->BoxSelection.Empty();
    Canvas->BoxStart = Canvas->Contour->Points[2].Position - FVector2D(0.01);
    Canvas->SelectInBox(Canvas->Contour->Points[2].Position + FVector2D(0.01));
    TestEqual(TEXT("Small box selects only its anchor"), Canvas->SelectedPoints.Num(), 1);
    Canvas->BoxSelection.Add(6);
    Canvas->SelectInBox(Canvas->BoxEnd);
    TestTrue(TEXT("Additive box preserves earlier selection"), Canvas->SelectedPoints.Contains(6));
    Canvas->Selected = 2;
    Canvas->DragPart = 0;
    const TArray<FTerSugetContourPoint> BeforeGroup = Canvas->Contour->Points;
    const FVector2D GroupDelta(0.04, -0.03);
    {
        const FScopedTransaction Move(FText::FromString(TEXT("Test Suget Group Move")));
        Canvas->Contour->Modify();
        Library->Modify();
        Canvas->MoveSelectedTo(BeforeGroup[2].Position + GroupDelta);
    }
    for (int32 Index = 0; Index < 8; ++Index)
    {
        const FVector2D Expected = BeforeGroup[Index].Position
            + (Index == 2 || Index == 6 ? GroupDelta : FVector2D::ZeroVector);
        TestTrue(TEXT("Only selected anchors receive identical delta"),
            Canvas->Contour->Points[Index].Position.Equals(Expected));
        TestTrue(TEXT("Group translation preserves both relative handles"),
            Canvas->Contour->Points[Index].Incoming.Equals(BeforeGroup[Index].Incoming)
                && Canvas->Contour->Points[Index].Outgoing.Equals(BeforeGroup[Index].Outgoing));
    }
    GEditor->UndoTransaction();
    Canvas->EditPose(Library, TEXT("Edited"), true);
    TestTrue(TEXT("One Undo restores entire group"),
        Canvas->Contour->Points[6].Position.Equals(BeforeGroup[6].Position)
            && Canvas->Contour->Points[2].Position.Equals(BeforeGroup[2].Position));
    const TArray<FTerSugetContourPoint> Source = Canvas->Contour->Points;
    const TArray<FTerSugetContourPoint> LeftBefore
        = Library->Poses[TEXT("Edited")].LeftEye.ContourPoints;
    Canvas->MirrorEye();
    const FTerSugetFacePreset& Mirrored = Library->Poses[TEXT("Edited")];
    for (int32 Index = 0; Index < 8; ++Index)
    {
        const FTerSugetContourPoint& From = Source[(8 - Index) % 8];
        const FTerSugetContourPoint& To = Mirrored.LeftEye.ContourPoints[Index];
        TestTrue(TEXT("Mirror uses current right eye and reverses anchor correspondence"),
            To.Position.Equals(FVector2D(1 - From.Position.X, From.Position.Y)));
        TestTrue(TEXT("Mirror swaps and reflects tangent handles"),
            To.Incoming.Equals(FVector2D(-From.Outgoing.X, From.Outgoing.Y))
                && To.Outgoing.Equals(FVector2D(-From.Incoming.X, From.Incoming.Y)));
        TestTrue(TEXT("Mirror leaves source eye untouched"),
            Mirrored.RightEye.ContourPoints[Index].Position.Equals(Source[Index].Position));
    }
    GEditor->UndoTransaction();
    TestTrue(TEXT("Undo restores opposite eye"),
        Library->Poses[TEXT("Edited")].LeftEye.ContourPoints[2].Position.Equals(
            LeftBefore[2].Position));
    return true;
}
#endif
