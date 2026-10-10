#pragma once

#include "CoreMinimal.h"
#include "Character/Suget/TerSugetFaceLibrary.h"
#include "MovieSceneNameableTrack.h"
#include "MovieSceneSection.h"
#include "Channels/MovieSceneChannelData.h"
#include "Channels/MovieSceneChannelTraits.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "Widgets/SCompoundWidget.h"
#include "UObject/GCObject.h"
#include "Widgets/Input/SSlider.h"
#include "TerSugetFaceSequencer.generated.h"

class ULevelSequence;
class ISequencer;
enum class EMovieSceneDataChangeType;

// --- 점형 키 하나의 포즈와 다음 키까지의 보간 방식. 시각은 채널에서 독립적으로 관리한다.
USTRUCT()
struct FTerSugetPoseValue
{
    GENERATED_BODY()
    // --- 라이브러리 포즈. None은 기준 얼굴로 돌아간다.
    UPROPERTY(EditAnywhere, Category = "Face")
    FName PoseName;

    // --- 이 키에서 다음 키로 이동할 때 사용하는 보간.
    UPROPERTY(EditAnywhere, Category = "Face")
    ETerSugetFaceBlend Blend = ETerSugetFaceBlend::Smooth;

    // --- 전환 커브 에셋은 키 이동·복제·Undo 후에도 원본 애니메이션과 함께 유지한다.
    UPROPERTY(EditAnywhere, Category = "Face",
        meta = (EditCondition = "Blend == ETerSugetFaceBlend::Curve", EditConditionHides))
    TObjectPtr<UCurveFloat> TransitionCurve;

    // --- 키별 전환 커브는 값으로 보관하여 키 복제·이동·Undo에 함께 따라간다.
    UPROPERTY()
    FRichCurve TransitionBlend;

    // --- 구조체 키 속성 창에는 UObject 소유자가 없으므로 목록 원천을 직접 보관한다.
    UPROPERTY()
    TObjectPtr<UTerSugetFaceAnimation> Source;

    TArray<FString> GetPoseNames() const;
};

// --- 언리얼 기본 키 선택·이동·복제·삭제를 사용하는 포즈 채널.
USTRUCT()
struct FTerSugetPoseChannel : public FMovieSceneChannel
{
    GENERATED_BODY()
    typedef FTerSugetPoseValue CurveValueType;
    TMovieSceneChannelData<FTerSugetPoseValue> GetData()
    {
        return TMovieSceneChannelData<FTerSugetPoseValue>(&Times, &Values, this, &Handles);
    }
    TMovieSceneChannelData<const FTerSugetPoseValue> GetData() const
    {
        return TMovieSceneChannelData<const FTerSugetPoseValue>(&Times, &Values);
    }
    virtual void GetKeys(const TRange<FFrameNumber>& Range, TArray<FFrameNumber>* OutTimes,
        TArray<FKeyHandle>* OutHandles) override;
    virtual void GetKeyTimes(
        TArrayView<const FKeyHandle> Keys, TArrayView<FFrameNumber> OutTimes) override;
    virtual void SetKeyTimes(
        TArrayView<const FKeyHandle> Keys, TArrayView<const FFrameNumber> NewTimes) override;
    virtual void DuplicateKeys(
        TArrayView<const FKeyHandle> Keys, TArrayView<FKeyHandle> NewHandles) override;
    virtual void DeleteKeys(TArrayView<const FKeyHandle> Keys) override;
    virtual void DeleteKeysFrom(FFrameNumber Time, bool bBefore) override;
    virtual void RemapTimes(const UE::MovieScene::IRetimingInterface& Retimer) override;
    virtual TRange<FFrameNumber> ComputeEffectiveRange() const override;
    virtual int32 GetNumKeys() const override { return Times.Num(); }
    virtual void Reset() override;
    virtual void Offset(FFrameNumber Delta) override;
    virtual FKeyHandle GetHandle(int32 Index) override { return GetData().GetHandle(Index); }
    virtual int32 GetIndex(FKeyHandle Handle) override { return GetData().GetIndex(Handle); }

  private:
    UPROPERTY(meta = (KeyTimes))
    TArray<FFrameNumber> Times;
    UPROPERTY(meta = (KeyValues))
    TArray<FTerSugetPoseValue> Values;
    UPROPERTY(Transient)
    FMovieSceneKeyHandleMap Handles;
};

template <>
struct TMovieSceneChannelTraits<FTerSugetPoseChannel>
    : TMovieSceneChannelTraitsBase<FTerSugetPoseChannel>
{
    enum
    {
        SupportsDefaults = false
    };
};

// --- 포즈 채널은 보간 숫자가 아니다. 실제 눈 형태는 얼굴 애니메이션 평가기에서 계산한다.
inline bool EvaluateChannel(
    const FTerSugetPoseChannel* Channel, FFrameTime Time, FTerSugetPoseValue& Value)
{
    return false;
}

// --- 눈 트랙의 보이지 않는 무한 섹션. 포즈는 길이가 없는 채널 키로만 편집한다.
UCLASS()
class UTerSugetPoseSection : public UMovieSceneSection
{
    GENERATED_BODY()
  public:
    UTerSugetPoseSection();
    UPROPERTY()
    FTerSugetPoseChannel Poses;

    // --- 기본 커브 에디터가 직접 편집하는 Center X/Y, HalfSize X/Y, Rotation 채널.
    UPROPERTY()
    FMovieSceneFloatChannel Motion[5];

    UPROPERTY()
    TObjectPtr<UTerSugetFaceAnimation> Source;

    UFUNCTION()
    TArray<FString> GetPoseNames() const;
};

// --- 좌우 눈 독립 트랙. Eye=2는 양쪽 동시 드롭만 받는 빈 배치 트랙이다.
UCLASS()
class UTerSugetPoseTrack : public UMovieSceneNameableTrack
{
    GENERATED_BODY()
  public:
    UPROPERTY()
    int32 Eye = 0;
    UPROPERTY()
    TObjectPtr<UTerSugetFaceAnimation> Source;

    virtual bool IsEmpty() const override { return Sections.IsEmpty(); }
    virtual bool SupportsType(TSubclassOf<UMovieSceneSection> Class) const override;
    virtual UMovieSceneSection* CreateNewSection() override;
    virtual const TArray<UMovieSceneSection*>& GetAllSections() const override { return Sections; }
    virtual bool HasSection(const UMovieSceneSection& Section) const override;
    virtual void RemoveAllAnimationData() override { Sections.Empty(); }

  private:
    virtual void AddSection(UMovieSceneSection& Section) override;
    virtual void RemoveSection(UMovieSceneSection& Section) override;
    virtual void RemoveSectionAt(int32 Index) override;
    UPROPERTY()
    TArray<UMovieSceneSection*> Sections;
};

// --- 기본 Sequencer UI와 기존 얼굴 Data Asset의 저장/평가를 연결하는 에디터 어댑터.
class STerSugetFaceSequencer final : public SCompoundWidget, public FGCObject
{
  public:
    SLATE_BEGIN_ARGS(STerSugetFaceSequencer) {}
    SLATE_EVENT(FSimpleDelegate, OnChanged)
    SLATE_EVENT(FSimpleDelegate, OnInvalid)
    SLATE_EVENT(FOnFloatValueChanged, OnScrub)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    virtual ~STerSugetFaceSequencer() override;
    // --- 선택 에셋으로 작업용 시퀀스를 교체한다. 로딩 콜백은 에셋 변경으로 취급하지 않는다.
    void LoadAnimation(UTerSugetFaceAnimation* Asset);

    // --- 점형 채널의 키를 원본 애니메이션에 반영한다. 잘못된 포즈/시간은 거부한다.
    bool SaveToAnimation();

    // --- 초 단위 스크럽과 기본 Sequencer 재생을 제어한다. 얼굴 평가는 외부 콜백이 수행한다.
    void SetTime(float Seconds);
    void TogglePlay();
    void Stop();
    bool IsPlaying() const;
    virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
    virtual FString GetReferencerName() const override { return TEXT("SugetFaceSequencer"); }

    // --- 기존 키 형식과 점형 채널 사이의 변환. 런타임에는 MovieScene 의존성이 없다.
    static ULevelSequence* MakeSequence(UTerSugetFaceAnimation* Asset);
    static bool ReadSequence(ULevelSequence* Sequence, UTerSugetFaceAnimation* Asset);
    static void PlacePose(ULevelSequence* Sequence, int32 Eye, FName Pose, FFrameNumber Time);

  private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FTerSugetSequencerTest;
#endif
    void TimeChanged();
    void DataChanged(EMovieSceneDataChangeType Type);
    void ObjectModified(UObject* Object);

    // --- 포즈 키 하나를 선택하면 다음 키까지의 정규화 전환 커브를 표시한다.
    void TransitionSelectionChanged();
    void SelectTransitionKey(UTerSugetPoseSection* Section, FKeyHandle Key);
    void RefreshTransitionCurve();
    void TransitionCurveChanged();
    FReply FitTransitionCurve();
    FText TransitionCurveText() const;
    int32 TransitionWidgetIndex() const;

    // --- Sequencer는 작업 UI, Sequence는 임시 시퀀스, Animation은 실제 저장 에셋이다.
    TSharedPtr<ISequencer> Sequencer;
    TSharedPtr<class FCurveEditor> CurveEditor;
    TSharedPtr<class SCurveEditorPanel> CurvePanel;
    TWeakObjectPtr<UTerSugetPoseSection> TransitionSection;
    FKeyHandle TransitionKey;
    FRichCurve EditingTransition;
    FString TransitionLabel;
    bool bEditingTransition = false;
    TObjectPtr<ULevelSequence> Sequence;
    TObjectPtr<UTerSugetFaceAnimation> Animation;
    FSimpleDelegate OnChanged;
    FSimpleDelegate OnInvalid;
    FOnFloatValueChanged OnScrub;
    // --- 로딩·Undo 복원 중 발생한 변경 통지가 다시 에셋을 덮어쓰지 않게 막는다.
    bool bLoading = false;
};

// --- 전용 트랙 UI 등록은 기존 TerEditor 모듈의 시작/종료에 맞춘다.
void RegisterSugetFaceSequencer();
void UnregisterSugetFaceSequencer();
