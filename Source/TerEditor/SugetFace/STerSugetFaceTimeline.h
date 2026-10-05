#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Input/SSlider.h"

class UTerSugetFaceAnimation;
class FScopedTransaction;
enum class ETerSugetFaceBlend : uint8;

// --- 포즈 목록의 항목. 클릭 선택과 타임라인으로 드래그하는 동작을 함께 제공한다.
class STerSugetPoseTile final : public SBorder
{
public:
    SLATE_BEGIN_ARGS(STerSugetPoseTile) {}
        SLATE_ARGUMENT(FName, PoseName)
        SLATE_EVENT(FSimpleDelegate, OnSelected)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
    FName PoseName;
    FSimpleDelegate OnSelected;
};

// --- 좌우 독립 키와 양쪽 동시 배치 영역. 드래그 한 번을 하나의 Undo 작업으로 기록한다.
class STerSugetFaceTimeline final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(STerSugetFaceTimeline) {}
        SLATE_ATTRIBUTE(UTerSugetFaceAnimation*, Animation)
        SLATE_ATTRIBUTE(float, Position)
        SLATE_EVENT(FSimpleDelegate, OnChanged)
        SLATE_EVENT(FOnFloatValueChanged, OnScrub)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    virtual ~STerSugetFaceTimeline() override;
    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FVector2D ComputeDesiredSize(float Scale) const override;
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry,
        const FSlateRect& CullingRect, FSlateWindowElementList& Elements, int32 Layer,
        const FWidgetStyle& Style, bool bEnabled) const override;
    virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override;
    virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
    virtual FReply OnDrop(const FGeometry& Geometry, const FDragDropEvent& Event) override;
    virtual FReply OnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FTerSugetTimelineTest;
#endif
    // --- 픽셀 위치를 재생 시간으로 바꾸고, 눈 트랙의 키를 선택한다.
    float TimeAt(const FGeometry& Geometry, float X) const;
    int32 TrackAt(float Y) const;
    int32 HitKey(const FGeometry& Geometry, const FVector2D& Point, int32 Track) const;
    void BeginEdit(const FText& Label);
    void FinishEdit();
    void DeleteSelected();
    void SetSelectedPose(FName Name);
    void SetSelectedBlend(ETerSugetFaceBlend Blend);
    void ShowKeyMenu(const FPointerEvent& Event);
    bool HasSelectedKey() const;

    TAttribute<UTerSugetFaceAnimation*> Animation;
    TAttribute<float> Position;
    FSimpleDelegate OnChanged;
    FOnFloatValueChanged OnScrub;
    TWeakObjectPtr<UTerSugetFaceAnimation> SelectedAnimation;
    TUniquePtr<FScopedTransaction> Transaction;
    int32 SelectedTrack = INDEX_NONE;
    int32 SelectedKey = INDEX_NONE;
    float DragOffset = 0;
    bool bDragging = false;
};
