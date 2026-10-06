#include "TerSugetFaceSequencer.h"
#include "STerSugetPoseTile.h"

#include "Editor.h"
#include "ISequencer.h"
#include "ISequencerModule.h"
#include "ISequencerSection.h"
#include "LevelSequence.h"
#include "MovieScene.h"
#include "MovieSceneTrackEditor.h"
#include "ScopedTransaction.h"
#include "SequencerSectionPainter.h"
#include "SequencerSettings.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "MovieSceneClipboard.h"
#include "SequencerChannelInterface.h"
#include "TimeToPixel.h"
#include "Styling/AppStyle.h"
#include "IPropertyTypeCustomization.h"
#include "DetailWidgetRow.h"
#include "IDetailChildrenBuilder.h"
#include "PropertyHandle.h"
#include "PropertyEditorModule.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Text/STextBlock.h"

TArray<FString> FTerSugetPoseValue::GetPoseNames() const
{
    return Source ? Source->GetPoseNames() : TArray<FString>{TEXT("None")};
}

// 기본 키 속성은 독립 구조체다. GetOptions 대신 키의 원천으로 포즈 선택기를 구성한다.
class FTerSugetPoseValueDetails final : public IPropertyTypeCustomization
{
  public:
    static TSharedRef<IPropertyTypeCustomization> Create()
    {
        return MakeShared<FTerSugetPoseValueDetails>();
    }
    virtual void CustomizeHeader(TSharedRef<IPropertyHandle> Handle, FDetailWidgetRow& Row,
        IPropertyTypeCustomizationUtils& Utils) override
    {
    }
    virtual void CustomizeChildren(TSharedRef<IPropertyHandle> Handle,
        IDetailChildrenBuilder& Builder, IPropertyTypeCustomizationUtils& Utils) override
    {
        PoseHandle = Handle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerSugetPoseValue, PoseName));
        TArray<void*> Values;
        Handle->AccessRawData(Values);
        if (Values.Num() == 1 && Values[0])
        {
            const FTerSugetPoseValue* Value = static_cast<FTerSugetPoseValue*>(Values[0]);
            for (const FString& Name : Value->GetPoseNames())
            {
                Names.Add(MakeShared<FString>(Name));
            }
        }
        Builder.AddCustomRow(FText::FromString(TEXT("포즈")))
            .NameContent()[PoseHandle->CreatePropertyNameWidget()]
            .ValueContent()
            .MinDesiredWidth(180)[SNew(SComboBox<TSharedPtr<FString>>)
                    .OptionsSource(&Names)
                    .OnGenerateWidget(this, &FTerSugetPoseValueDetails::MakeRow)
                    .OnSelectionChanged(this, &FTerSugetPoseValueDetails::Select)[SNew(STextBlock)
                            .Text(this, &FTerSugetPoseValueDetails::SelectedText)]];
        Builder.AddProperty(
            Handle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerSugetPoseValue, Blend))
                .ToSharedRef());
    }

  private:
    TSharedRef<SWidget> MakeRow(TSharedPtr<FString> Name)
    {
        return SNew(STextBlock).Text(FText::FromString(*Name));
    }
    void Select(TSharedPtr<FString> Name, ESelectInfo::Type Type)
    {
        if (Name.IsValid()) PoseHandle->SetValue(FName(**Name));
    }
    FText SelectedText() const
    {
        FName Name;
        PoseHandle->GetValue(Name);
        return FText::FromName(Name);
    }
    TSharedPtr<IPropertyHandle> PoseHandle;
    TArray<TSharedPtr<FString>> Names;
};

template <> FName MovieSceneClipboard::GetKeyTypeName<FTerSugetPoseValue>()
{
    return TEXT("TerSugetPoseValue");
}

void FTerSugetPoseChannel::GetKeys(const TRange<FFrameNumber>& Range,
    TArray<FFrameNumber>* OutTimes, TArray<FKeyHandle>* OutHandles)
{
    GetData().GetKeys(Range, OutTimes, OutHandles);
}

void FTerSugetPoseChannel::GetKeyTimes(
    TArrayView<const FKeyHandle> Keys, TArrayView<FFrameNumber> OutTimes)
{
    GetData().GetKeyTimes(Keys, OutTimes);
}

void FTerSugetPoseChannel::SetKeyTimes(
    TArrayView<const FKeyHandle> Keys, TArrayView<const FFrameNumber> NewTimes)
{
    GetData().SetKeyTimes(Keys, NewTimes);
}

void FTerSugetPoseChannel::DuplicateKeys(
    TArrayView<const FKeyHandle> Keys, TArrayView<FKeyHandle> NewHandles)
{
    GetData().DuplicateKeys(Keys, NewHandles);
}

void FTerSugetPoseChannel::DeleteKeys(TArrayView<const FKeyHandle> Keys)
{
    GetData().DeleteKeys(Keys);
}

void FTerSugetPoseChannel::DeleteKeysFrom(FFrameNumber Time, bool bBefore)
{
    GetData().DeleteKeysFrom(Time, bBefore);
}

void FTerSugetPoseChannel::RemapTimes(const UE::MovieScene::IRetimingInterface& Retimer)
{
    GetData().RemapTimes(Retimer);
}

TRange<FFrameNumber> FTerSugetPoseChannel::ComputeEffectiveRange() const
{
    return GetData().GetTotalRange();
}

void FTerSugetPoseChannel::Reset()
{
    Times.Reset();
    Values.Reset();
    Handles.Reset();
}

void FTerSugetPoseChannel::Offset(FFrameNumber Delta)
{
    GetData().Offset(Delta);
}

UTerSugetPoseSection::UTerSugetPoseSection()
{
    bSupportsInfiniteRange = true;
    SetRange(TRange<FFrameNumber>::All());
    FMovieSceneChannelMetaData Meta;
    Meta.SetIdentifiers(TEXT("Pose"), FText::FromString(TEXT("포즈")));
    Meta.bCanCollapseToTrack = true;
    Meta.WeakOwningObject = this;
    ChannelProxy = MakeShared<FMovieSceneChannelProxy>(Poses, Meta);
}

static FDelegateHandle SugetTrackEditorHandle;

TArray<FString> UTerSugetPoseSection::GetPoseNames() const
{
    return Source ? Source->GetPoseNames() : TArray<FString>{TEXT("None")};
}

bool UTerSugetPoseTrack::SupportsType(TSubclassOf<UMovieSceneSection> Class) const
{
    return Class == UTerSugetPoseSection::StaticClass();
}

UMovieSceneSection* UTerSugetPoseTrack::CreateNewSection()
{
    UTerSugetPoseSection* Section
        = NewObject<UTerSugetPoseSection>(this, NAME_None, RF_Transactional);
    Section->Source = Source;
    return Section;
}

bool UTerSugetPoseTrack::HasSection(const UMovieSceneSection& Section) const
{
    return Sections.Contains(&Section);
}

void UTerSugetPoseTrack::AddSection(UMovieSceneSection& Section)
{
    Sections.Add(&Section);
}

void UTerSugetPoseTrack::RemoveSection(UMovieSceneSection& Section)
{
    Sections.Remove(&Section);
}

void UTerSugetPoseTrack::RemoveSectionAt(int32 Index)
{
    Sections.RemoveAt(Index);
}

class FTerSugetPoseSectionUI final : public FSequencerSection
{
  public:
    explicit FTerSugetPoseSectionUI(UMovieSceneSection& Section) : FSequencerSection(Section) {}
    virtual FText GetSectionTitle() const override { return FText::GetEmpty(); }
    // 섹션 배경과 길이 핸들을 숨긴다. 점은 기본 Sequencer 키 렌더러가 그린다.
    virtual bool SectionIsResizable() const override { return false; }
    virtual int32 OnPaintSection(FSequencerSectionPainter& Painter) const override
    {
        const UTerSugetPoseSection* Section = CastChecked<UTerSugetPoseSection>(WeakSection.Get());
        const auto Data = Section->Poses.GetData();
        const auto Times = Data.GetTimes();
        const auto Values = Data.GetValues();
        const FTimeToPixel& Converter = Painter.GetTimeConverter();
        for (int32 Index = 0; Index < Times.Num(); ++Index)
        {
            const float X = Converter.FrameToPixel(Times[Index]);
            const float NextX = Index + 1 < Times.Num() ? Converter.FrameToPixel(Times[Index + 1])
                                                        : Painter.SectionGeometry.GetLocalSize().X;
            if (NextX - X < 85) continue;
            FSlateDrawElement::MakeText(Painter.DrawElements, Painter.LayerId,
                Painter.SectionGeometry.ToPaintGeometry(
                    FVector2D(80, 14), FSlateLayoutTransform(FVector2D(X + 8, 3))),
                Values[Index].PoseName.ToString(), FAppStyle::GetFontStyle("SmallFont"),
                ESlateDrawEffect::None, FLinearColor(0.7f, 0.7f, 0.7f));
        }
        return Painter.LayerId + 1;
    }
};

class FTerSugetPoseTrackEditor final : public FMovieSceneTrackEditor
{
  public:
    explicit FTerSugetPoseTrackEditor(TSharedRef<ISequencer> Sequencer)
        : FMovieSceneTrackEditor(Sequencer)
    {
    }
    static TSharedRef<ISequencerTrackEditor> Create(TSharedRef<ISequencer> Sequencer)
    {
        return MakeShared<FTerSugetPoseTrackEditor>(Sequencer);
    }
    virtual bool SupportsType(TSubclassOf<UMovieSceneTrack> Class) const override
    {
        return Class == UTerSugetPoseTrack::StaticClass();
    }
    virtual TSharedRef<ISequencerSection> MakeSectionInterface(
        UMovieSceneSection& Section, UMovieSceneTrack& Track, FGuid Binding) override
    {
        return MakeShared<FTerSugetPoseSectionUI>(Section);
    }
    virtual bool OnAllowDrop(const FDragDropEvent& Event, FSequencerDragDropParams& Params) override
    {
        const TSharedPtr<FTerSugetPoseDrag> Drag = Event.GetOperationAs<FTerSugetPoseDrag>();
        const UTerSugetPoseTrack* Track = Cast<UTerSugetPoseTrack>(Params.Track.Get());
        // 드롭 미리보기는 양 끝이 필요하다. 점형 키에는 한 틱의 유한 범위를 제공한다.
        Params.FrameRange = TRange<FFrameNumber>(Params.FrameNumber, Params.FrameNumber + 1);
        return Drag && Track && Track->Source && Track->Source->Library
            && Track->Source->Library->Poses.Contains(Drag->PoseName);
    }
    virtual FReply OnDrop(
        const FDragDropEvent& Event, const FSequencerDragDropParams& Params) override
    {
        FSequencerDragDropParams Check = Params;
        if (!OnAllowDrop(Event, Check)) return FReply::Unhandled();
        UTerSugetPoseTrack* Track = CastChecked<UTerSugetPoseTrack>(Params.Track.Get());
        ULevelSequence* Sequence
            = Cast<ULevelSequence>(GetSequencer()->GetFocusedMovieSceneSequence());
        STerSugetFaceSequencer::PlacePose(Sequence, Track->Eye,
            Event.GetOperationAs<FTerSugetPoseDrag>()->PoseName, Params.FrameNumber);
        GetSequencer()->NotifyMovieSceneDataChanged(
            EMovieSceneDataChangeType::MovieSceneStructureItemAdded);
        return FReply::Handled();
    }
};

void RegisterSugetFaceSequencer()
{
    ISequencerModule& Module = FModuleManager::LoadModuleChecked<ISequencerModule>("Sequencer");
    Module.RegisterChannelInterface<FTerSugetPoseChannel>();
    FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor")
        .RegisterCustomPropertyTypeLayout(TEXT("TerSugetPoseValue"),
            FOnGetPropertyTypeCustomizationInstance::CreateStatic(
                &FTerSugetPoseValueDetails::Create));
    SugetTrackEditorHandle = Module.RegisterTrackEditor(
        FOnCreateTrackEditor::CreateStatic(&FTerSugetPoseTrackEditor::Create));
}

void UnregisterSugetFaceSequencer()
{
    if (FPropertyEditorModule* Properties
        = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
    {
        Properties->UnregisterCustomPropertyTypeLayout(TEXT("TerSugetPoseValue"));
    }
    if (ISequencerModule* Module = FModuleManager::GetModulePtr<ISequencerModule>("Sequencer"))
    {
        Module->UnRegisterTrackEditor(SugetTrackEditorHandle);
    }
}

// 작업용 시퀀스는 영구 저장하지 않는다. 기존 Data Asset이 유일한 저장 원천이다.
ULevelSequence* STerSugetFaceSequencer::MakeSequence(UTerSugetFaceAnimation* Asset)
{
    ULevelSequence* Result = NewObject<ULevelSequence>(
        GetTransientPackage(), NAME_None, RF_Transient | RF_Transactional);
    Result->Initialize();
    UMovieScene* Scene = Result->GetMovieScene();
    Scene->SetFlags(RF_Transactional);
    // 기존 키 시각을 1/24000초 정밀도로 보존하고, 표시 프레임은 60fps로 스냅한다.
    Scene->SetTickResolutionDirectly(FFrameRate(24000, 1));
    Scene->SetDisplayRate(FFrameRate(60, 1));
    const FFrameRate Rate = Scene->GetTickResolution();
    const float Duration = Asset ? FMath::Max(0.001f, Asset->Duration) : 1;
    Scene->SetPlaybackRange(0, Rate.AsFrameTime(Duration).RoundToFrame().Value);
    Scene->SetWorkingRange(0, Duration);
    Scene->SetViewRange(0, Duration);
    static const TCHAR* Names[] = {TEXT("왼쪽 눈"), TEXT("오른쪽 눈"), TEXT("양쪽 배치")};
    for (int32 Eye = 0; Eye < 3; ++Eye)
    {
        UTerSugetPoseTrack* Track = Scene->AddTrack<UTerSugetPoseTrack>();
        Track->Eye = Eye;
        Track->Source = Asset;
        Track->SetDisplayName(FText::FromString(Names[Eye]));
        if (!Asset || Eye == 2) continue;
        const TArray<FTerSugetFaceKey>& Keys = Eye == 0 ? Asset->LeftKeys : Asset->RightKeys;
        UTerSugetPoseSection* Section
            = CastChecked<UTerSugetPoseSection>(Track->CreateNewSection());
        Track->UMovieSceneTrack::AddSection(*Section);
        for (const FTerSugetFaceKey& Key : Keys)
        {
            FTerSugetPoseValue Value;
            Value.PoseName = Key.PoseName;
            Value.Blend = Key.Blend;
            Value.Source = Asset;
            Section->Poses.GetData().AddKey(Rate.AsFrameTime(Key.Time).RoundToFrame(), Value);
        }
    }
    return Result;
}

bool STerSugetFaceSequencer::ReadSequence(ULevelSequence* Sequence, UTerSugetFaceAnimation* Asset)
{
    // 좌우 키를 임시 배열에 검증한 뒤 원본에 반영한다. 양쪽 배치 트랙은 저장 대상이 아니다.
    if (!Sequence || !Asset) return false;
    UMovieScene* Scene = Sequence->GetMovieScene();
    const FFrameRate Rate = Scene->GetTickResolution();
    const float Duration = Rate.AsSeconds(Scene->GetPlaybackRange().GetUpperBoundValue());
    if (Duration <= 0) return false;
    TArray<FTerSugetFaceKey> Left;
    TArray<FTerSugetFaceKey> Right;
    for (UMovieSceneTrack* RawTrack : Scene->GetTracks())
    {
        UTerSugetPoseTrack* Track = Cast<UTerSugetPoseTrack>(RawTrack);
        if (!Track || Track->Eye == 2) continue;
        for (UMovieSceneSection* RawSection : Track->GetAllSections())
        {
            const UTerSugetPoseSection* Section = Cast<UTerSugetPoseSection>(RawSection);
            if (!Section) return false;
            const auto Data = Section->Poses.GetData();
            for (int32 Index = 0; Index < Data.GetTimes().Num(); ++Index)
            {
                FTerSugetFaceKey Key;
                Key.Time = Rate.AsSeconds(Data.GetTimes()[Index]);
                Key.PoseName = Data.GetValues()[Index].PoseName;
                Key.Blend = Data.GetValues()[Index].Blend;
                const bool bMissing = !Key.PoseName.IsNone()
                    && (!Asset->Library || !Asset->Library->Poses.Contains(Key.PoseName));
                if (Key.Time < 0 || Key.Time > Duration || bMissing) return false;
                (Track->Eye == 0 ? Left : Right).Add(Key);
            }
        }
    }
    // 초↔프레임 변환의 반 프레임 오차는 편집으로 취급하지 않는다.
    const float TimeTolerance = 0.5f * Rate.AsInterval() + SMALL_NUMBER;
    bool bChanged = !FMath::IsNearlyEqual(Asset->Duration, Duration, TimeTolerance);
    const TArray<FTerSugetFaceKey>* Old[] = {&Asset->LeftKeys, &Asset->RightKeys};
    const TArray<FTerSugetFaceKey>* New[] = {&Left, &Right};
    for (int32 Eye = 0; Eye < 2; ++Eye)
    {
        if (Old[Eye]->Num() != New[Eye]->Num())
        {
            bChanged = true;
            continue;
        }
        TArray<bool> Matched;
        Matched.Init(false, New[Eye]->Num());
        // 채널은 시간순으로 정렬한다. 순서만 달라진 원본 배열은 다시 저장하지 않는다.
        for (const FTerSugetFaceKey& A : *Old[Eye])
        {
            bool bFound = false;
            for (int32 Index = 0; Index < New[Eye]->Num(); ++Index)
            {
                const FTerSugetFaceKey& B = (*New[Eye])[Index];
                if (Matched[Index] || !FMath::IsNearlyEqual(A.Time, B.Time, TimeTolerance)
                    || A.PoseName != B.PoseName || A.Blend != B.Blend)
                    continue;
                Matched[Index] = true;
                bFound = true;
                break;
            }
            bChanged |= !bFound;
        }
    }
    if (!bChanged) return true;
    Asset->Modify();
    Asset->Duration = Duration;
    Asset->LeftKeys = MoveTemp(Left);
    Asset->RightKeys = MoveTemp(Right);
    Asset->MarkPackageDirty();
    return true;
}

void STerSugetFaceSequencer::PlacePose(
    ULevelSequence* Sequence, int32 Eye, FName Pose, FFrameNumber Time)
{
    if (!Sequence) return;
    UMovieScene* Scene = Sequence->GetMovieScene();
    const FFrameNumber End = Scene->GetPlaybackRange().GetUpperBoundValue();
    Time = FMath::Clamp(Time, FFrameNumber(0), End);
    const FScopedTransaction Transaction(FText::FromString(TEXT("Place Suget Sequencer Pose")));
    for (UMovieSceneTrack* RawTrack : Scene->GetTracks())
    {
        UTerSugetPoseTrack* Track = Cast<UTerSugetPoseTrack>(RawTrack);
        if (!Track || Track->Eye == 2 || (Eye != 2 && Track->Eye != Eye)) continue;
        Track->Modify();
        UTerSugetPoseSection* Section;
        if (Track->GetAllSections().IsEmpty())
        {
            Section = CastChecked<UTerSugetPoseSection>(Track->CreateNewSection());
            Track->UMovieSceneTrack::AddSection(*Section);
        }
        else
            Section = CastChecked<UTerSugetPoseSection>(Track->GetAllSections()[0]);
        Section->Modify();
        FTerSugetPoseValue Value;
        Value.PoseName = Pose;
        Value.Source = Track->Source;
        // 같은 시각에 드롭하면 중복 점 대신 기존 키의 포즈를 교체한다.
        Section->Poses.GetData().UpdateOrAddKey(Time, Value);
    }
    // 드롭 트랜잭션 안에서 저장 원천도 기록해 Undo 시 Data Asset을 함께 복원한다.
    for (UMovieSceneTrack* RawTrack : Scene->GetTracks())
    {
        if (UTerSugetPoseTrack* Track = Cast<UTerSugetPoseTrack>(RawTrack))
        {
            ReadSequence(Sequence, Track->Source);
            break;
        }
    }
}

void STerSugetFaceSequencer::Construct(const FArguments& Args)
{
    OnChanged = Args._OnChanged;
    OnInvalid = Args._OnInvalid;
    OnScrub = Args._OnScrub;
    Sequence = MakeSequence(nullptr);
    FSequencerInitParams Params;
    Params.RootSequence = Sequence;
    Params.ViewParams.UniqueName = "TerSugetFace";
    USequencerSettings* Settings
        = USequencerSettingsContainer::GetOrCreate<USequencerSettings>(TEXT("TerSugetFace"));
    if (Settings->GetTreeViewWidth() < 400) Settings->SetTreeViewWidth(400);
    Sequencer
        = FModuleManager::LoadModuleChecked<ISequencerModule>("Sequencer").CreateSequencer(Params);
    Sequencer->OnGlobalTimeChanged().AddSP(this, &STerSugetFaceSequencer::TimeChanged);
    Sequencer->OnMovieSceneDataChanged().AddSP(this, &STerSugetFaceSequencer::DataChanged);
    FCoreUObjectDelegates::OnObjectModified.AddSP(this, &STerSugetFaceSequencer::ObjectModified);
    ChildSlot[Sequencer->GetSequencerWidget()];
}

STerSugetFaceSequencer::~STerSugetFaceSequencer()
{
    Sequencer->OnGlobalTimeChanged().RemoveAll(this);
    FCoreUObjectDelegates::OnObjectModified.RemoveAll(this);
    Sequencer->OnMovieSceneDataChanged().RemoveAll(this);
    Sequencer->Close();
}

void STerSugetFaceSequencer::AddReferencedObjects(FReferenceCollector& Collector)
{
    Collector.AddReferencedObject(Sequence);
    Collector.AddReferencedObject(Animation);
}

void STerSugetFaceSequencer::LoadAnimation(UTerSugetFaceAnimation* Asset)
{
    TGuardValue<bool> Guard(bLoading, true);
    Animation = Asset;
    Stop();
    Sequence = MakeSequence(Asset);
    Sequencer->ResetToNewRootSequence(*Sequence);
    Sequencer->SetViewRange(
        TRange<double>(0, Asset ? Asset->Duration : 1), EViewRangeInterpolation::Immediate);
}

bool STerSugetFaceSequencer::SaveToAnimation()
{
    return ReadSequence(Sequence, Animation);
}

void STerSugetFaceSequencer::TimeChanged()
{
    if (!bLoading) OnScrub.ExecuteIfBound(Sequencer->GetLocalTime().AsSeconds());
}

void STerSugetFaceSequencer::DataChanged(EMovieSceneDataChangeType Type)
{
    if (bLoading || GIsTransacting || !Animation) return;
    if (SaveToAnimation())
        OnChanged.ExecuteIfBound();
    else
        OnInvalid.ExecuteIfBound();
}

// Sequencer가 구간/트랙을 변경하기 전에 원본 키도 같은 트랜잭션에 기록한다.
void STerSugetFaceSequencer::ObjectModified(UObject* Object)
{
    if (!bLoading && !GIsTransacting && Animation && Sequence && Object->IsIn(Sequence))
    {
        Animation->Modify(false);
    }
}

void STerSugetFaceSequencer::SetTime(float Seconds)
{
    Stop();
    Sequencer->SetLocalTime(Sequence->GetMovieScene()->GetTickResolution().AsFrameTime(Seconds));
}

void STerSugetFaceSequencer::TogglePlay()
{
    if (IsPlaying())
    {
        Stop();
        return;
    }
    if (Animation && Sequencer->GetLocalTime().AsSeconds() >= Animation->Duration) SetTime(0);
    Sequencer->SetPlaybackStatus(EMovieScenePlayerStatus::Playing);
}

void STerSugetFaceSequencer::Stop()
{
    if (Sequencer->GetPlaybackStatus() != EMovieScenePlayerStatus::Stopped)
    {
        Sequencer->SetPlaybackStatus(EMovieScenePlayerStatus::Stopped);
    }
}

bool STerSugetFaceSequencer::IsPlaying() const
{
    return Sequencer->GetPlaybackStatus() == EMovieScenePlayerStatus::Playing;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSugetSequencerTest, "Ter.SugetFace.SequencerEditing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerSugetSequencerTest::RunTest(const FString& Parameters)
{
    UTerSugetFaceLibrary* Library = NewObject<UTerSugetFaceLibrary>();
    FTerSugetFacePreset TestPose;
    TestPose.LeftEye.HalfSize = FVector2D(0.05, 0.08);
    Library->Poses.Add(TEXT("Pose"), TestPose);
    UTerSugetFaceAnimation* Asset
        = NewObject<UTerSugetFaceAnimation>(GetTransientPackage(), NAME_None, RF_Transactional);
    Asset->Library = Library;
    Asset->Duration = 2;
    FTerSugetFaceKey Key;
    Key.Time = 0.5f;
    Key.PoseName = TEXT("Pose");
    Key.Blend = ETerSugetFaceBlend::Hold;
    Asset->LeftKeys.Add(Key);
    TSharedRef<STerSugetFaceSequencer> Editor = SNew(STerSugetFaceSequencer);
    Editor->LoadAnimation(Asset);
    TestTrue(TEXT("Round trip"), Editor->SaveToAnimation());
    TestEqual(TEXT("Empty right preserved"), Asset->RightKeys.Num(), 0);
    TestTrue(TEXT("Blend preserved"), Asset->LeftKeys[0].Blend == ETerSugetFaceBlend::Hold);
    UMovieScene* Scene = Editor->Sequence->GetMovieScene();
    UTerSugetPoseTrack* Left = CastChecked<UTerSugetPoseTrack>(Scene->GetTracks()[0]);
    UTerSugetPoseSection* Section = CastChecked<UTerSugetPoseSection>(Left->GetAllSections()[0]);
    TestTrue(TEXT("Key dropdown uses animation library"),
        Section->Poses.GetData().GetValues()[0].GetPoseNames().Contains(TEXT("Pose")));
    FTerSugetPoseTrackEditor TrackEditor(Editor->Sequencer.ToSharedRef());
    FDragDropEvent DropEvent(FPointerEvent(), FTerSugetPoseDrag::New(TEXT("Pose")));
    FSequencerDragDropParams DropParams(
        Left, 0, FGuid(), FFrameNumber(12000), TRange<FFrameNumber>::All());
    TestTrue(TEXT("Native drag accepted"), TrackEditor.OnAllowDrop(DropEvent, DropParams));
    TestEqual(TEXT("Drop preview lower bound"), DropParams.FrameRange.GetLowerBoundValue(),
        FFrameNumber(12000));
    TestEqual(TEXT("Drop preview upper bound"), DropParams.FrameRange.GetUpperBoundValue(),
        FFrameNumber(12001));
    TestTrue(
        TEXT("Native drop handled"), TrackEditor.OnDrop(DropEvent, DropParams).IsEventHandled());
    TestTrue(TEXT("Dropped key dropdown uses animation library"),
        Section->Poses.GetData().GetValues()[0].GetPoseNames().Contains(TEXT("Pose")));
    TestTrue(TEXT("Section has no duration bar"),
        Section->GetRange().GetLowerBound().IsOpen()
            && Section->GetRange().GetUpperBound().IsOpen());
    FKeyHandle Handle = Section->Poses.GetHandle(0);
    TestTrue(TEXT("Native pose key properties available"),
        Sequencer::GetKeyStruct(
            Section->GetChannelProxy().MakeHandle<FTerSugetPoseChannel>(0), Handle)
            .IsValid());
    {
        const FScopedTransaction Move(FText::FromString(TEXT("Test Suget Sequencer Move")));
        Section->Modify();
        const FFrameNumber NewTime(24000);
        Section->Poses.SetKeyTimes(MakeArrayView(&Handle, 1), MakeArrayView(&NewTime, 1));
        Editor->Sequencer->NotifyMovieSceneDataChanged(
            EMovieSceneDataChangeType::TrackValueChanged);
    }
    TestEqual(TEXT("Native key move updates asset"), Asset->LeftKeys[0].Time, 1.0f);
    GEditor->UndoTransaction();
    TestEqual(TEXT("Undo restores source asset"), Asset->LeftKeys[0].Time, 0.5f);
    GEditor->RedoTransaction();
    TestEqual(TEXT("Redo restores source asset"), Asset->LeftKeys[0].Time, 1.0f);
    STerSugetFaceSequencer::PlacePose(Editor->Sequence, 2, TEXT("Pose"), FFrameNumber(36000));
    TestEqual(TEXT("Both adds left"), Asset->LeftKeys.Num(), 2);
    TestEqual(TEXT("Both adds right"), Asset->RightKeys.Num(), 1);
    TestEqual(TEXT("Both time"), Asset->RightKeys[0].Time, 1.5f);
    Section->Poses.GetData().GetValues()[0].PoseName = TEXT("Missing");
    TestFalse(TEXT("Missing pose refused"), Editor->SaveToAnimation());
    TestEqual(
        TEXT("Bad edits leave asset intact"), Asset->LeftKeys[0].PoseName, FName(TEXT("Pose")));
    Section->Poses.GetData().GetValues()[0].PoseName = TEXT("Pose");
    {
        const FScopedTransaction Delete(FText::FromString(TEXT("Test Suget Sequencer Delete")));
        Section->Modify();
        Handle = Section->Poses.GetHandle(0);
        Section->Poses.DeleteKeys(MakeArrayView(&Handle, 1));
        Editor->Sequencer->NotifyMovieSceneDataChanged(
            EMovieSceneDataChangeType::MovieSceneStructureItemRemoved);
    }
    TestEqual(TEXT("Native delete updates asset"), Asset->LeftKeys.Num(), 1);
    GEditor->UndoTransaction();
    TestEqual(TEXT("Undo deletion"), Asset->LeftKeys.Num(), 2);
    FTerSugetFacePreset Before;
    FTerSugetFacePreset After;
    Asset->Evaluate(1.25f, FTerSugetFacePreset(), Before);
    Editor->LoadAnimation(Asset);
    Editor->SaveToAnimation();
    Asset->Evaluate(1.25f, FTerSugetFacePreset(), After);
    TestEqual(TEXT("Evaluation after reload"), After.LeftEye.HalfSize, Before.LeftEye.HalfSize);
    static const TCHAR* AssetNames[]
        = {TEXT("DA_SugetContourBlink"), TEXT("DA_SugetContourSad"), TEXT("DA_SugetContourSmile")};
    for (const TCHAR* Name : AssetNames)
    {
        const FString Path
            = FString::Printf(TEXT("/Game/Ter/Character/Suget/Face/Contour/%s.%s"), Name, Name);
        UTerSugetFaceAnimation* Original = LoadObject<UTerSugetFaceAnimation>(nullptr, *Path);
        if (!TestNotNull(Path, Original)) continue;
        UTerSugetFaceAnimation* Copy = DuplicateObject(Original, GetTransientPackage());
        ULevelSequence* RoundTrip = STerSugetFaceSequencer::MakeSequence(Copy);
        TestTrue(Name, STerSugetFaceSequencer::ReadSequence(RoundTrip, Copy));
        TestEqual(TEXT("Left count retained"), Copy->LeftKeys.Num(), Original->LeftKeys.Num());
        TestEqual(TEXT("Right count retained"), Copy->RightKeys.Num(), Original->RightKeys.Num());
        const TArray<FTerSugetFaceKey>* Originals[] = {&Original->LeftKeys, &Original->RightKeys};
        const TArray<FTerSugetFaceKey>* Copies[] = {&Copy->LeftKeys, &Copy->RightKeys};
        for (int32 Eye = 0; Eye < 2; ++Eye)
        {
            for (int32 Index = 0; Index < Copies[Eye]->Num(); ++Index)
            {
                const FTerSugetFaceKey& A = (*Originals[Eye])[Index];
                const FTerSugetFaceKey& B = (*Copies[Eye])[Index];
                TestEqual(TEXT("Pose retained"), A.PoseName, B.PoseName);
                TestTrue(TEXT("Blend retained"), A.Blend == B.Blend);
                TestTrue(TEXT("Subframe precision"), FMath::Abs(A.Time - B.Time) <= 1.0f / 24000);
            }
        }
    }
    return true;
}
#endif
