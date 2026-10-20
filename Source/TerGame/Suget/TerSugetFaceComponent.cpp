#include "Suget/TerSugetFaceComponent.h"
#include "Suget/TerSugetFaceLibrary.h"
#include "Suget/Customization/TerSugetPaintComponent.h"

#include "Components/MeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

namespace TerSugetFaceParameters
{
    const FName Scalars[] = {
        TEXT("UVAspectRatio"),
        TEXT("LeftEyeRotation"), TEXT("LeftEyeEmission"), TEXT("LeftEyeAtlasFrame"),
        TEXT("RightEyeRotation"), TEXT("RightEyeEmission"), TEXT("RightEyeAtlasFrame")
    };
    const FName Vectors[] = {
        TEXT("LeftEyeCenter"), TEXT("LeftEyeHalfSize"), TEXT("LeftEyeColor"),
        TEXT("LeftEyePoint0"), TEXT("LeftEyeHandle0"),
        TEXT("LeftEyePoint1"), TEXT("LeftEyeHandle1"),
        TEXT("LeftEyePoint2"), TEXT("LeftEyeHandle2"),
        TEXT("LeftEyePoint3"), TEXT("LeftEyeHandle3"),
        TEXT("LeftEyePoint4"), TEXT("LeftEyeHandle4"),
        TEXT("LeftEyePoint5"), TEXT("LeftEyeHandle5"),
        TEXT("LeftEyePoint6"), TEXT("LeftEyeHandle6"),
        TEXT("LeftEyePoint7"), TEXT("LeftEyeHandle7"),
        TEXT("RightEyeCenter"), TEXT("RightEyeHalfSize"), TEXT("RightEyeColor"),
        TEXT("RightEyePoint0"), TEXT("RightEyeHandle0"),
        TEXT("RightEyePoint1"), TEXT("RightEyeHandle1"),
        TEXT("RightEyePoint2"), TEXT("RightEyeHandle2"),
        TEXT("RightEyePoint3"), TEXT("RightEyeHandle3"),
        TEXT("RightEyePoint4"), TEXT("RightEyeHandle4"),
        TEXT("RightEyePoint5"), TEXT("RightEyeHandle5"),
        TEXT("RightEyePoint6"), TEXT("RightEyeHandle6"),
        TEXT("RightEyePoint7"), TEXT("RightEyeHandle7"),
    };
}

static bool AreEyesEqual(const FTerSugetEyeSettings& A, const FTerSugetEyeSettings& B);
static FTerSugetEyeSettings PlaceBlinkPose(const FTerSugetEyeSettings& Base,
    const FTerSugetEyeSettings& Open, const FTerSugetEyeSettings& Pose);

// 생성과 얼굴 초기화

UTerSugetFaceComponent::UTerSugetFaceComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;

    RightEye.Center.X = 0.71875;
    RightEye.Center.Y = 0.5;

    LeftEye.Center.X = 0.28125;
    LeftEye.Center.Y = 0.5;
}

bool UTerSugetFaceComponent::InitializeFace()
{
    // BP 재생성 후 FaceMaterial은 늦게 복원될 수 있으므로 MID 부모도 확인한다.
    UMaterialInterface* Material = PoseLibrary && PoseLibrary->bUseTextureAtlas
        ? PoseLibrary->AtlasMaterial.Get() : FaceMaterial.Get();
    UTerSugetPaintComponent* Paint = GetOwner() ? GetOwner()->FindComponentByClass<UTerSugetPaintComponent>() : nullptr;
    if (Paint) Material = Paint->GetVisorMaterial(Material);
    if (DynamicMaterial && DynamicMaterial->Parent == Material) return true;
    DynamicMaterial = nullptr;
    LastParameterMaterial.Reset();

    if (!Material || !GetOwner())
    {
        UE_LOG(LogTemp, Warning, TEXT("Suget SDF Face: assign a Face Material on %s"),
            *GetNameSafe(GetOwner()));
        return false;
    }

    // 메시를 지정하지 않았으면 해당 슬롯이 있는 첫 메시를 사용한다.
    if (!FaceMesh)
    {
        TArray<UMeshComponent*> Meshes;
        GetOwner()->GetComponents(Meshes);
        for (UMeshComponent* Mesh : Meshes)
        {
            if (Mesh->GetMaterialIndex(MaterialSlot) != INDEX_NONE)
            {
                FaceMesh = Mesh;
                break;
            }
        }
    }

    const int32 Slot = FaceMesh ? FaceMesh->GetMaterialIndex(MaterialSlot) : INDEX_NONE;
    if (Slot == INDEX_NONE)
    {
        UE_LOG(LogTemp, Warning, TEXT("Suget SDF Face: %s has no visor slot %s"),
            *GetNameSafe(GetOwner()), *MaterialSlot.ToString());
        return false;
    }

    // 봇마다 독립 MID를 만들어 다른 봇의 눈 설정에 영향을 주지 않는다.
    DynamicMaterial = FaceMesh->CreateDynamicMaterialInstance(Slot, Material);

    if (!DynamicMaterial) return false;
    if (Paint) Paint->BindVisorMaterial(DynamicMaterial);

    // 표정 시작값을 즉시 맞춘다. 이미 진행 중인 시선이 있으면 Tick을 유지한다.
    AppliedEyes[0] = LeftEye;
    AppliedEyes[1] = RightEye;

    TargetEyes[0] = LeftEye;
    TargetEyes[1] = RightEye;

    EyeDuration[0] = EyeDuration[1] = 0.0f;
    SetComponentTickEnabled(HasActiveGaze());
    WriteEyeParameters();

    return true;
}

// 표정 요청과 진입 연출. 같은 요청은 재시작하지 않고 새 요청은 현재 화면에서 이어진다.
bool UTerSugetFaceComponent::SetExpressionByName(
    FName ExpressionName, bool bInterpolate, bool bBlinkBeforeChange)
{
    const FTerSugetFacePreset* Preset = FindPose(ExpressionName);
    if (!Preset || ExpressionName.IsNone()) return false;
    const FTerSugetFacePreset Goal = *Preset;
    const bool bChanged = ActivePresetName != ExpressionName || !AreEyesEqual(LeftEye, Goal.LeftEye)
        || !AreEyesEqual(RightEye, Goal.RightEye);
    // 저장된 이름이 같아도 연기 중 화면은 다를 수 있으므로 현재 표시에서 복귀시킨다.
    if (!bChanged && bInterpolate
        && (!PlayingAnimation || bPlayingExpressionEntry || bPlayingExpressionLoop)) return true;
    if (HasBegunPlay() && !InitializeFace()) return false;

    const FTerSugetFaceExpression* Definition
        = PoseLibrary ? PoseLibrary->Expressions.Find(ExpressionName) : nullptr;
    if (Definition && HasBegunPlay())
    {
        // 진입 중 새 요청은 현재 보이는 얼굴에서 바로 보간한다. 반복 요청은 위에서 제외한다.
        const FTerSugetFacePreset Displayed = GetDisplayedPose();
        const bool bWasEntry = bPlayingExpressionEntry;
        const double Now = GetWorld()->GetTimeSeconds();
        const bool bAllowEntry = !bWasEntry
            && (!bHasExpressionRequest
                || Now - LastExpressionRequestTime
                    >= FMath::Max(0.0f, PoseLibrary->EntryAnimationInterval));
        if (bInterpolate)
        {
            LastExpressionRequestTime = Now;
            bHasExpressionRequest = true;
        }
        PlayingAnimation = nullptr;
        bPlayingExpressionEntry = bPlayingExpressionLoop = false;
        bBlinking = bExpressionBlink = bWaitingForBlink = false;
        EyeDuration[0] = EyeDuration[1] = 0;
        AppliedEyes[0] = Displayed.LeftEye;
        AppliedEyes[1] = Displayed.RightEye;
        LeftEye = Goal.LeftEye;
        RightEye = Goal.RightEye;
        PresetName = ActivePresetName = ExpressionName;
        FTerSugetFacePreset Checked;
        UTerSugetFaceAnimation* Entry = Definition->EntryAnimation;
        if (bInterpolate && bBlinkBeforeChange && bAllowEntry && Entry
            && Entry->Library == PoseLibrary && Entry->Evaluate(0, Displayed, Checked))
        {
            EntryStartPose = Displayed;
            PlayingAnimation = Entry;
            bPlayingExpressionEntry = true;
            AnimationElapsed = 0;
            bExpressionPending = true;
            GetWorld()->GetTimerManager().ClearTimer(AutoBlinkTimer);
            SetComponentTickEnabled(true);
        }
        else
        {
            SetEyeSettings(ETerSugetFaceEye::Left, Goal.LeftEye, bInterpolate);
            SetEyeSettings(ETerSugetFaceEye::Right, Goal.RightEye, bInterpolate);
            bExpressionPending = bChanged;
        }
        WriteEyeParameters();
        if (bChanged) OnExpressionPresetChanged.Broadcast(ExpressionName);
        if (ActivePresetName == ExpressionName && bExpressionPending && !bPlayingExpressionEntry
            && EyeDuration[0] <= 0 && EyeDuration[1] <= 0)
        {
            CompleteExpression();
        }
        else if (ActivePresetName == ExpressionName && !bExpressionPending
            && !bPlayingExpressionEntry)
        {
            // 시작 시 저장된 표정과 같은 요청이어도 지정된 루프는 시작한다.
            StartExpressionLoop();
        }
        return true;
    }

    // 연기 중 새 감정도 실제 표시된 형태에서 출발한다. 깜빡임 중에는 기존 기준 눈을 유지한다.
    if (!bBlinking)
    {
        const FTerSugetFacePreset Displayed = GetDisplayedPose();
        AppliedEyes[0] = Displayed.LeftEye;
        AppliedEyes[1] = Displayed.RightEye;
    }
    PlayingAnimation = nullptr;
    bPlayingExpressionEntry = bPlayingExpressionLoop = false;
    EyeDuration[0] = EyeDuration[1] = 0.0f;
    bExpressionPending = false;
    bWaitingForBlink = false;
    PresetName = ExpressionName;
    ActivePresetName = ExpressionName;
    if (!HasBegunPlay() || !bInterpolate)
    {
        bBlinking = false;
        bExpressionBlink = false;
        SetEyeSettings(ETerSugetFaceEye::Left, Goal.LeftEye, false);
        SetEyeSettings(ETerSugetFaceEye::Right, Goal.RightEye, false);
        bExpressionPending = HasBegunPlay() && bChanged;
        ScheduleAutoBlink();
    }
    else
    {
        LeftEye = Goal.LeftEye;
        RightEye = Goal.RightEye;
        const bool bCanBlink = !bHasExpressionBlinkEnded
            || GetWorld()->GetTimeSeconds() - LastExpressionBlinkEnd
                >= FMath::Max(0.0f, ExpressionBlinkInterval);
        if (!bBlinking && bBlinkBeforeChange && bCanBlink && Blink()) bExpressionBlink = true;
        // 새 요청은 진행 중 깜빡임을 다시 시작하지 않고 최신 목표만 교체한다.
        bWaitingForBlink = bBlinking;
        bExpressionPending = true;
        if (!bWaitingForBlink) BeginExpressionInterpolation();
    }
    if (bChanged) OnExpressionPresetChanged.Broadcast(ExpressionName);
    // 변경 델리게이트에서 다른 요청이 들어왔으면 이전 요청의 완료를 알리지 않는다.
    if (ActivePresetName == ExpressionName && bExpressionPending && !bWaitingForBlink
        && EyeDuration[0] <= 0.0f && EyeDuration[1] <= 0.0f)
        CompleteExpression();
    return true;
}

// 깜빡임과 수동 얼굴 애니메이션. 최종 표정은 일시적인 연출과 분리한다.
bool UTerSugetFaceComponent::Blink()
{
    if (!HasBegunPlay() || bBlinking || (PlayingAnimation && !bPlayingExpressionLoop)) return false;
    const FName Names[] = {BlinkPoses.Open, BlinkPoses.ClosingDrop, BlinkPoses.Closed,
        BlinkPoses.OpeningMound, BlinkPoses.OpeningDrop, BlinkPoses.Oval};
    // 모든 형태가 연결되었을 때만 시작한다. 원본 목록은 읽고 복사할 뿐 변경하지 않는다.
    for (int32 Index = 0; Index < 6; ++Index)
    {
        const FTerSugetFacePreset* Pose = FindPose(Names[Index]);
        if (Names[Index].IsNone() || !Pose) return false;
        BlinkPoseSnapshots[Index] = *Pose;
    }
    if (!InitializeFace()) return false;
    if (bPlayingExpressionLoop)
    {
        const FTerSugetFacePreset Displayed = GetDisplayedPose();
        AppliedEyes[0] = Displayed.LeftEye;
        AppliedEyes[1] = Displayed.RightEye;
    }
    ActiveBlinkDuration = FMath::Max(0.001f, BlinkDuration);
    BlinkElapsed = 0.0f;
    bBlinking = true;
    GetWorld()->GetTimerManager().ClearTimer(AutoBlinkTimer);
    SetComponentTickEnabled(true);
    return true;
}

void UTerSugetFaceComponent::SetAutoBlinkEnabled(bool bEnabled)
{
    bAutoBlinkEnabled = bEnabled;
    ScheduleAutoBlink();
}

bool UTerSugetFaceComponent::PlayFaceAnimation(UTerSugetFaceAnimation* Animation)
{
    if (!HasBegunPlay() || !Animation || bBlinking) return false;
    if (PlayingAnimation == Animation) return false;
    FTerSugetFacePreset Base;
    Base.LeftEye = AppliedEyes[0];
    Base.RightEye = AppliedEyes[1];
    FTerSugetFacePreset Result;
    if (!Animation->Evaluate(0.0f, Base, Result) || !InitializeFace()) return false;
    bPlayingExpressionEntry = bPlayingExpressionLoop = false;
    bExpressionPending = false;
    PlayingAnimation = Animation;
    AnimationElapsed = 0.0f;
    WriteEyeParameters();
    SetComponentTickEnabled(true);
    return true;
}

void UTerSugetFaceComponent::StopFaceAnimation()
{
    const bool bWasEntry = bPlayingExpressionEntry;
    const bool bWasLoop = bPlayingExpressionLoop;
    const FTerSugetFacePreset Displayed = GetDisplayedPose();
    PlayingAnimation = nullptr;
    bPlayingExpressionEntry = bPlayingExpressionLoop = false;
    if (bWasLoop)
    {
        AppliedEyes[0] = LeftEye;
        AppliedEyes[1] = RightEye;
    }
    if (bWasEntry)
    {
        AppliedEyes[0] = Displayed.LeftEye;
        AppliedEyes[1] = Displayed.RightEye;
        BeginExpressionInterpolation();
    }
    WriteEyeParameters();
    SetComponentTickEnabled(
        HasActiveGaze() || bBlinking || EyeDuration[0] > 0.0f || EyeDuration[1] > 0.0f);
}

// BP Setter와 표정 목록. Details 변경도 같은 런타임 요청 경로로 전달한다.
void UTerSugetFaceComponent::SetPresetName(FName ExpressionName)
{
    if (ExpressionName.IsNone())
    {
        bExpressionPending = false;
        bWaitingForBlink = false;
        PresetName = NAME_None;
        ActivePresetName = NAME_None;
        return;
    }
    if (!SetExpressionByName(ExpressionName, HasBegunPlay())) PresetName = ActivePresetName;
}

TArray<FString> UTerSugetFaceComponent::GetExpressionPresetNames() const
{
    TArray<FString> Names;
    Names.Add(TEXT("None"));
    if (PoseLibrary && !PoseLibrary->Expressions.IsEmpty())
    {
        for (const auto& Entry : PoseLibrary->Expressions)
        {
            if (!Entry.Key.IsNone()) Names.Add(Entry.Key.ToString());
        }
        Names.Sort();
        return Names;
    }
    for (const TPair<FName, FTerSugetFacePreset>& Entry : ExpressionPresets)
    {
        if (!Entry.Key.IsNone()) Names.Add(Entry.Key.ToString());
    }
    if (PoseLibrary)
    {
        for (const TPair<FName, FTerSugetFacePreset>& Entry : PoseLibrary->Poses)
        {
            if (!Entry.Key.IsNone()) Names.AddUnique(Entry.Key.ToString());
        }
    }
    Names.Sort();
    return Names;
}

void UTerSugetFaceComponent::SetEyeSettings(
    ETerSugetFaceEye Eye, const FTerSugetEyeSettings& Settings, bool bInterpolate)
{
    if (bPlayingExpressionEntry || bPlayingExpressionLoop)
    {
        const FTerSugetFacePreset Displayed = GetDisplayedPose();
        AppliedEyes[0] = Displayed.LeftEye;
        AppliedEyes[1] = Displayed.RightEye;
        PlayingAnimation = nullptr;
        bPlayingExpressionEntry = bPlayingExpressionLoop = false;
    }
    // 직접 눈을 편집하면 이전 감정 요청은 취소한다. 감정 내부 호출은 끝난 뒤 예약을 복원한다.
    bExpressionPending = false;
    bWaitingForBlink = false;
    // 선택한 눈만 갱신한다. Both이면 좌우 눈 모두 같은 요청을 받는다.
    const int32 First = Eye == ETerSugetFaceEye::Right ? 1 : 0;
    const int32 Last = Eye == ETerSugetFaceEye::Left ? 0 : 1;
    for (int32 Index = First; Index <= Last; ++Index)
    {
        // 같은 목표의 반복 요청은 보간 시간을 다시 시작하지 않는다.
        if (DynamicMaterial && bInterpolate && AreEyesEqual(TargetEyes[Index], Settings)
            && (EyeDuration[Index] > 0.0f || AreEyesEqual(AppliedEyes[Index], Settings)))
            continue;
        FTerSugetEyeSettings& Target = Index == 0 ? LeftEye : RightEye;
        Target = Settings;
        TargetEyes[Index] = Settings;
        // 이동 중 새 요청이 와도 현재 보이는 값에서 출발하여 눈이 튀지 않게 한다.
        StartEyes[Index] = AppliedEyes[Index];
        EyeElapsed[Index] = 0.0f;
        EyeDuration[Index] = bInterpolate ? FMath::Max(0.0f, InterpolationDuration) : 0.0f;
        if (EyeDuration[Index] == 0.0f)
        {
            AppliedEyes[Index] = Target;
        }
    }
    if (DynamicMaterial)
    {
        WriteEyeParameters();
        SetComponentTickEnabled(HasActiveGaze() || PlayingAnimation || bBlinking
            || EyeDuration[0] > 0.0f || EyeDuration[1] > 0.0f);
    }
}

void UTerSugetFaceComponent::SetLeftEye(FTerSugetEyeSettings Settings)
{
    SetEyeSettings(ETerSugetFaceEye::Left, Settings);
}

void UTerSugetFaceComponent::SetRightEye(FTerSugetEyeSettings Settings)
{
    SetEyeSettings(ETerSugetFaceEye::Right, Settings);
}

// 주요 실행 흐름

void UTerSugetFaceComponent::BeginPlay()
{
    Super::BeginPlay();
    // 저장된 선택을 먼저 적용하여 시작 시 기본 눈으로 되돌아가지 않게 한다.
    SetExpressionByName(PresetName, false);
    InitializeFace();
    ScheduleAutoBlink();
}

void UTerSugetFaceComponent::TickComponent(
    float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    DeltaTime = FMath::Max(0.0f, DeltaTime);
    UpdateGaze(DeltaTime);
    // 예약 표정은 눈을 뜨면서 적용한다. 종료 후 기존 표정에서 보간을 다시 시작하지 않는다.
    if (bBlinking)
    {
        BlinkElapsed += DeltaTime;
        bBlinking = BlinkElapsed < ActiveBlinkDuration;
        if (!bBlinking)
        {
            if (bExpressionBlink)
            {
                bHasExpressionBlinkEnded = true;
                LastExpressionBlinkEnd = GetWorld()->GetTimeSeconds()
                    - FMath::Max(0.0f, BlinkElapsed - ActiveBlinkDuration);
                bExpressionBlink = false;
            }
            if (bWaitingForBlink)
            {
                AppliedEyes[0] = TargetEyes[0] = LeftEye;
                AppliedEyes[1] = TargetEyes[1] = RightEye;
                bWaitingForBlink = false;
            }
            ScheduleAutoBlink();
        }
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        if (EyeDuration[Index] <= 0.0f) continue;
        EyeElapsed[Index] += DeltaTime;
        const float Progress = FMath::Clamp(EyeElapsed[Index] / EyeDuration[Index], 0.0f, 1.0f);
        const FTerSugetEyeSettings& Target = TargetEyes[Index];
        // Smoothstep로 시작과 끝을 완화하고, 종료 프레임에는 목표값을 정확히 적용한다.
        const float Alpha = Progress * Progress * (3.0f - 2.0f * Progress);
        AppliedEyes[Index] = Progress >= 1.0f
            ? Target
            : UTerSugetFaceAnimation::BlendEyes(StartEyes[Index], Target, Alpha);
        if (Progress >= 1.0f)
        {
            EyeDuration[Index] = 0.0f;
        }
    }
    if (PlayingAnimation && !bBlinking)
    {
        AnimationElapsed += DeltaTime;
        if (AnimationElapsed >= FMath::Max(0.001f, PlayingAnimation->Duration))
        {
            if (bPlayingExpressionLoop)
            {
                AnimationElapsed = FMath::Fmod(AnimationElapsed,
                    FMath::Max(0.001f, PlayingAnimation->Duration));
            }
            else
            {
                if (bPlayingExpressionEntry)
                {
                    FTerSugetFacePreset EndPose;
                    PlayingAnimation->Evaluate(PlayingAnimation->Duration, EntryStartPose, EndPose);
                    AppliedEyes[0] = EndPose.LeftEye;
                    AppliedEyes[1] = EndPose.RightEye;
                }
                PlayingAnimation = nullptr;
                if (bPlayingExpressionEntry)
                {
                    bPlayingExpressionEntry = false;
                    BeginExpressionInterpolation();
                }
            }
        }
    }
    WriteEyeParameters();
    if (bExpressionPending && !bWaitingForBlink && !bBlinking && !bPlayingExpressionEntry
        && EyeDuration[0] <= 0.0f && EyeDuration[1] <= 0.0f)
        CompleteExpression();
    // 표정·깜빡임·애니메이션·시선 동작이 모두 끝나면 Tick을 멈춘다.
    SetComponentTickEnabled(HasActiveGaze() || bBlinking || PlayingAnimation
        || EyeDuration[0] > 0.0f || EyeDuration[1] > 0.0f);
}

void UTerSugetFaceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(AutoBlinkTimer);
    bBlinking = false;
    bExpressionPending = false;
    bWaitingForBlink = false;
    bExpressionBlink = false;
    bHasExpressionBlinkEnded = false;
    LastExpressionBlinkEnd = 0.0;
    PlayingAnimation = nullptr;
    bPlayingExpressionEntry = bPlayingExpressionLoop = bHasExpressionRequest = false;
    Gaze[0] = Gaze[1] = FGazeState();
    SetComponentTickEnabled(false);
    DynamicMaterial = nullptr;
    LastParameterMaterial.Reset();
    Super::EndPlay(EndPlayReason);
}

// 내부 머티리얼 반영과 에디터 갱신

void UTerSugetFaceComponent::WriteEyeParameters()
{
    if (!DynamicMaterial) return;
    static_assert(UE_ARRAY_COUNT(TerSugetFaceParameters::Scalars) == UE_ARRAY_COUNT(LastScalarParameters));
    static_assert(UE_ARRAY_COUNT(TerSugetFaceParameters::Vectors) == UE_ARRAY_COUNT(LastVectorParameters));
    static_assert(UTerSugetEyeContour::PointCount == 8);

    const bool bAtlas = UsesTextureAtlas();
    if (LastParameterMaterial.Get() != DynamicMaterial || bLastParameterAtlasMode != bAtlas)
    {
        LastParameterMaterial = DynamicMaterial;
        bLastParameterAtlasMode = bAtlas;
        WrittenScalarParameters = 0;
        WrittenVectorParameters = 0;
        bAtlasSettingsWritten = false;
    }
    auto WriteScalar = [this](int32 Slot, float Value)
    {
        const uint8 Bit = uint8(1u << Slot);
        if (!(WrittenScalarParameters & Bit) || LastScalarParameters[Slot] != Value)
        {
            DynamicMaterial->SetScalarParameterValue(TerSugetFaceParameters::Scalars[Slot], Value);
            LastScalarParameters[Slot] = Value;
            WrittenScalarParameters |= Bit;
        }
    };
    auto WriteVector = [this](int32 Slot, const FLinearColor& Value)
    {
        const uint64 Bit = uint64(1) << Slot;
        if (!(WrittenVectorParameters & Bit) || LastVectorParameters[Slot] != Value)
        {
            DynamicMaterial->SetVectorParameterValue(TerSugetFaceParameters::Vectors[Slot], Value);
            LastVectorParameters[Slot] = Value;
            WrittenVectorParameters |= Bit;
        }
    };
    WriteScalar(0, FMath::Max(0.0001f, UVAspectRatio));

    const FTerSugetFacePreset Displayed = GetGazePose();
    if (bAtlas)
    {
        const int32 Columns = FMath::Clamp(PoseLibrary->AtlasColumns, 1, 1024);
        const int32 Rows = FMath::Clamp(PoseLibrary->AtlasRows, 1, 1024);
        UTexture2D* Texture = PoseLibrary->AtlasTexture;
        const FLinearColor Grid(Columns, Rows, 0, 0);
        const FLinearColor Texel(Texture ? 1.0f / FMath::Max(1, Texture->GetSizeX()) : 0,
            Texture ? 1.0f / FMath::Max(1, Texture->GetSizeY()) : 0, 0, 0);
        const FLinearColor ReferenceHalfSize(FMath::Max(0.0001, PoseLibrary->AtlasReferenceHalfSize.X),
            FMath::Max(0.0001, PoseLibrary->AtlasReferenceHalfSize.Y), 0, 0);
        const float LeftFrame = FMath::Clamp(Displayed.LeftEye.AtlasFrame, 0, Columns * Rows - 1);
        const float RightFrame = FMath::Clamp(Displayed.RightEye.AtlasFrame, 0, Columns * Rows - 1);
        if (!bAtlasSettingsWritten || LastAtlasLibrary.Get() != PoseLibrary
            || LastAtlasTexture.Get() != Texture || LastAtlasGrid != Grid
            || LastAtlasTexel != Texel || LastAtlasReferenceHalfSize != ReferenceHalfSize)
        {
            // Use the full library writer on settings changes; otherwise only send changed frames.
            PoseLibrary->WriteAtlasParameters(DynamicMaterial, Displayed);
            LastAtlasLibrary = PoseLibrary;
            LastAtlasTexture = Texture;
            LastAtlasGrid = Grid;
            LastAtlasTexel = Texel;
            LastAtlasReferenceHalfSize = ReferenceHalfSize;
            bAtlasSettingsWritten = true;
            LastScalarParameters[3] = LeftFrame;
            LastScalarParameters[6] = RightFrame;
            WrittenScalarParameters |= (1u << 3) | (1u << 6);
        }
        WriteScalar(3, LeftFrame);
        WriteScalar(6, RightFrame);
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const FTerSugetEyeSettings& Eye = Index == 0 ? Displayed.LeftEye : Displayed.RightEye;
        const int32 ScalarBase = 1 + Index * 3;
        const int32 VectorBase = Index * 19;
        bool bContour = false;
        if (!bAtlas)
        {
            // 8점 윤곽만 전달한다. 잘못된 점은 기존 수치 모양으로 대체하지 않고 눈을 숨긴다.
            bContour = Eye.ContourPoints.Num() == UTerSugetEyeContour::PointCount;
            for (const FTerSugetContourPoint& Point : Eye.ContourPoints)
            {
                bContour &= !Point.Position.ContainsNaN() && !Point.Incoming.ContainsNaN()
                    && !Point.Outgoing.ContainsNaN();
            }
            if (bContour)
            {
                for (int32 PointIndex = 0; PointIndex < UTerSugetEyeContour::PointCount; ++PointIndex)
                {
                    const FTerSugetContourPoint& Point = Eye.ContourPoints[PointIndex];
                    WriteVector(VectorBase + 3 + PointIndex * 2,
                        FLinearColor(Point.Position.X, Point.Position.Y, Point.Incoming.X, Point.Incoming.Y));
                    WriteVector(VectorBase + 4 + PointIndex * 2,
                        FLinearColor(Point.Outgoing.X, Point.Outgoing.Y, 0, 0));
                }
            }
        }
        WriteVector(VectorBase, FLinearColor(Eye.Center.X, Eye.Center.Y, 0.0f, 0.0f));
        WriteVector(VectorBase + 1, FLinearColor(FMath::Max(0.0001, Eye.HalfSize.X),
            FMath::Max(0.0001, Eye.HalfSize.Y), 0.0f, 0.0f));
        WriteVector(VectorBase + 2, Eye.Color);
        WriteScalar(ScalarBase, Eye.Rotation);
        WriteScalar(ScalarBase + 1, (bContour || bAtlas) ? FMath::Max(0.0f, Eye.Emission) : 0.0f);
    }
}

// 에디터 속성 변경 처리

void UTerSugetFaceComponent::PostApplyToComponent()
{
    Super::PostApplyToComponent();
    if (!HasBegunPlay()) return;
    const FTerSugetFacePreset* Preset = FindPose(PresetName);
    if (!Preset || PresetName.IsNone()) return;
    // 메시 Details 변경은 BeginPlay 후 저장 이름을 복원한다. 변경/완료 알림 없이 동기화한다.
    ActivePresetName = PresetName;
    SetEyeSettings(ETerSugetFaceEye::Left, Preset->LeftEye, false);
    SetEyeSettings(ETerSugetFaceEye::Right, Preset->RightEye, false);
    InitializeFace();
    StartExpressionLoop();
    ScheduleAutoBlink();
}

#if WITH_EDITOR
void UTerSugetFaceComponent::PreEditChange(FProperty* PropertyAboutToChange)
{
    // 프리셋 편집은 에디터 미리보기와 실행 중 MID를 재생성하지 않고 직접 반영한다.
    if (PropertyAboutToChange)
    {
        const FName Name = PropertyAboutToChange->GetFName();
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, PresetName)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, PoseLibrary)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, ExpressionPresets))
            return;
    }
    // PIE 눈 설정 편집으로 컴포넌트가 재생성되어 MID가 유실되지 않게 한다.
    if (HasBegunPlay() && PropertyAboutToChange)
    {
        const FName Name = PropertyAboutToChange->GetFName();
        if (PropertyAboutToChange->GetOwnerStruct() == FTerSugetEyeSettings::StaticStruct()
            || PropertyAboutToChange->GetOwnerStruct() == TBaseStructure<FVector2D>::Get()
            || PropertyAboutToChange->GetOwnerStruct() == TBaseStructure<FLinearColor>::Get()
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, LeftEye)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, RightEye)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, PresetName)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, bAutoBlinkEnabled)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, AutoBlinkMinInterval)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, AutoBlinkMaxInterval)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, BlinkDuration)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, ExpressionBlinkInterval)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, BlinkPoses)
            || PropertyAboutToChange->GetOwnerStruct() == FTerSugetBlinkPoses::StaticStruct()
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, UVAspectRatio)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, InterpolationDuration))
        {
            return;
        }
    }
    Super::PreEditChange(PropertyAboutToChange);
}

void UTerSugetFaceComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
    // PIE Details 편집도 BP Setter와 같은 경로로 반영하여 MID와 보간 상태를 유지한다.
    const FName Name = PropertyChangedEvent.MemberProperty
        ? PropertyChangedEvent.MemberProperty->GetFName()
        : PropertyChangedEvent.GetPropertyName();
    if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, PresetName)
        || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, PoseLibrary)
        || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, ExpressionPresets))
    {
        SetPresetName(PresetName);
        // 배치 액터는 PIE 없이도 선택한 표정을 표시한다. BP 템플릿에는 MID를 만들지 않는다.
        if (!HasBegunPlay() && !IsTemplate() && GetOwner() && !GetOwner()->IsTemplate())
        {
            InitializeFace();
        }
        return;
    }
    if (HasBegunPlay())
    {
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, bAutoBlinkEnabled)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, AutoBlinkMinInterval)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, AutoBlinkMaxInterval))
        {
            ScheduleAutoBlink();
            return;
        }
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, BlinkDuration)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, BlinkPoses)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, ExpressionBlinkInterval))
            return;
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, LeftEye))
        {
            SetLeftEye(LeftEye);
            return;
        }
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, RightEye))
        {
            SetRightEye(RightEye);
            return;
        }
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, UVAspectRatio)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, InterpolationDuration))
        {
            WriteEyeParameters();
            return;
        }
    }
    Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif

// 내부 비교 및 보간 보조 함수

// 표정 이름은 최종 포즈로 해석하고, 중간 포즈는 라이브러리에서 직접 찾는다.
const FTerSugetFacePreset* UTerSugetFaceComponent::FindPose(FName Name) const
{
    if (PoseLibrary)
    {
        if (const FTerSugetFaceExpression* Expression = PoseLibrary->Expressions.Find(Name))
            return PoseLibrary->Poses.Find(Expression->FinalPose);
        if (const FTerSugetFacePreset* Pose = PoseLibrary->Poses.Find(Name)) return Pose;
    }
    return ExpressionPresets.Find(Name);
}

void UTerSugetFaceComponent::ScheduleAutoBlink()
{
    if (!GetWorld() || !HasBegunPlay()) return;
    FTimerManager& Timers = GetWorld()->GetTimerManager();
    Timers.ClearTimer(AutoBlinkTimer);
    if (!bAutoBlinkEnabled || bBlinking) return;
    const float Minimum = FMath::Max(0.1f, FMath::Min(AutoBlinkMinInterval, AutoBlinkMaxInterval));
    const float Maximum
        = FMath::Max(Minimum, FMath::Max(AutoBlinkMinInterval, AutoBlinkMaxInterval));
    // 매번 새 간격을 뽑는다. 기다리는 동안 얼굴 컴포넌트 Tick은 켜지 않는다.
    Timers.SetTimer(AutoBlinkTimer, this, &UTerSugetFaceComponent::TryAutoBlink,
        FMath::FRandRange(Minimum, Maximum), false);
}

void UTerSugetFaceComponent::TryAutoBlink()
{
    if (!bAutoBlinkEnabled) return;
    const FTerSugetFaceExpression* Expression
        = PoseLibrary ? PoseLibrary->Expressions.Find(ActivePresetName) : nullptr;
    // 표정별 허용은 자동 실행만 제한한다. 다음 예약에서 목록의 최신 설정을 다시 읽는다.
    if (Expression && !Expression->bAllowAutoBlink)
    {
        ScheduleAutoBlink();
        return;
    }
    // 수동 연기와 표정/시선 보간을 방해하지 않는다. 바쁘면 다음 무작위 시점에 다시 시도한다.
    if (bExpressionPending || (PlayingAnimation && !bPlayingExpressionLoop)
        || EyeDuration[0] > 0.0f || EyeDuration[1] > 0.0f
        || !Blink())
        ScheduleAutoBlink();
}

void UTerSugetFaceComponent::BeginExpressionInterpolation()
{
    FTerSugetFacePreset Goal;
    Goal.LeftEye = LeftEye;
    Goal.RightEye = RightEye;
    SetEyeSettings(ETerSugetFaceEye::Left, Goal.LeftEye, true);
    SetEyeSettings(ETerSugetFaceEye::Right, Goal.RightEye, true);
    bWaitingForBlink = false;
    bExpressionPending = true;
}

void UTerSugetFaceComponent::CompleteExpression()
{
    bExpressionPending = false;
    bWaitingForBlink = false;
    if (PoseLibrary && PoseLibrary->Expressions.Contains(ActivePresetName)) ScheduleAutoBlink();
    StartExpressionLoop();
    OnExpressionApplied.Broadcast(ActivePresetName);
}

void UTerSugetFaceComponent::StartExpressionLoop()
{
    const FTerSugetFaceExpression* Definition
        = PoseLibrary ? PoseLibrary->Expressions.Find(ActivePresetName) : nullptr;
    UTerSugetFaceAnimation* Loop = Definition ? Definition->LoopAnimation.Get() : nullptr;
    FTerSugetFacePreset Base;
    Base.LeftEye = LeftEye;
    Base.RightEye = RightEye;
    FTerSugetFacePreset Checked;
    if (!HasBegunPlay() || !Loop || Loop->Library != PoseLibrary
        || !Loop->Evaluate(0, Base, Checked)) return;

    // None 키는 매 프레임 달라지는 화면이 아닌 고정 최종 포즈를 참조한다.
    EntryStartPose = Base;
    PlayingAnimation = Loop;
    bPlayingExpressionLoop = true;
    AnimationElapsed = 0;
    SetComponentTickEnabled(true);
}

FTerSugetFacePreset UTerSugetFaceComponent::GetDisplayedPose() const
{
    // 새 표정의 시작값에는 시선과 바운스를 포함하지 않는다. 두 효과는 최종 출력에서 더한다.
    FTerSugetFacePreset Result;
    Result.LeftEye = EvaluateBlinkEye(0);
    Result.RightEye = EvaluateBlinkEye(1);
    if (PlayingAnimation && !bBlinking)
    {
        const FTerSugetFacePreset Base
            = bPlayingExpressionEntry || bPlayingExpressionLoop ? EntryStartPose : Result;
        PlayingAnimation->Evaluate(AnimationElapsed, Base, Result);
    }
    return Result;
}

FTerSugetEyeSettings UTerSugetFaceComponent::EvaluateBlinkEye(int32 EyeIndex) const
{
    const FTerSugetEyeSettings& Base = AppliedEyes[EyeIndex];
    if (!bBlinking) return Base;
    static const int32 Sequence[2][8] = {{0, 0, 1, 2, 3, 4, 5, 0}, {0, 1, 2, 3, 4, 5, 0, 0}};
    const float Frame = FMath::Clamp(BlinkElapsed / ActiveBlinkDuration * 8.0f, 0.0f, 7.0f);
    const int32 First = FMath::FloorToInt(Frame);
    const int32 Last = FMath::Min(First + 1, 7);
    const float Progress = Frame - First;
    const float Alpha = Progress * Progress * (3.0f - 2.0f * Progress);
    const int32 FirstPose = Sequence[EyeIndex][First];
    const int32 LastPose = Sequence[EyeIndex][Last];
    const FTerSugetEyeSettings& Open
        = EyeIndex == 0 ? BlinkPoseSnapshots[0].LeftEye : BlinkPoseSnapshots[0].RightEye;
    const FTerSugetEyeSettings& Start = EyeIndex == 0 ? BlinkPoseSnapshots[FirstPose].LeftEye
                                                      : BlinkPoseSnapshots[FirstPose].RightEye;
    const FTerSugetEyeSettings& End = EyeIndex == 0 ? BlinkPoseSnapshots[LastPose].LeftEye
                                                    : BlinkPoseSnapshots[LastPose].RightEye;
    // 수동 깜빡임은 현재 표정으로 복귀한다. 감정 요청은 좌우가 닫힌 뒤 최신 표정으로 열린다.
    FTerSugetEyeSettings Result = UTerSugetFaceAnimation::BlendEyes(
        FirstPose == 0 ? Base : PlaceBlinkPose(Base, Open, Start),
        LastPose == 0 ? Base : PlaceBlinkPose(Base, Open, End), Alpha);
    if (bWaitingForBlink)
    {
        const float ClosedFrame = EyeIndex == 0 ? 3.0f : 2.0f;
        const float OpenFrame = EyeIndex == 0 ? 7.0f : 6.0f;
        const float Reveal
            = FMath::Clamp((Frame - ClosedFrame) / (OpenFrame - ClosedFrame), 0.0f, 1.0f);
        const FTerSugetEyeSettings& Goal = EyeIndex == 0 ? LeftEye : RightEye;
        Result = Reveal >= 1.0f ? Goal
                                : UTerSugetFaceAnimation::BlendEyes(
                                      Result, Goal, Reveal * Reveal * (3.0f - 2.0f * Reveal));
    }
    return Result;
}

static FTerSugetEyeSettings PlaceBlinkPose(const FTerSugetEyeSettings& Base,
    const FTerSugetEyeSettings& Open, const FTerSugetEyeSettings& Pose)
{
    FTerSugetEyeSettings Result = Pose;
    const FVector2D Scale(Base.HalfSize.X / FMath::Max(0.0001, Open.HalfSize.X),
        Base.HalfSize.Y / FMath::Max(0.0001, Open.HalfSize.Y));
    Result.Center = Base.Center + (Pose.Center - Open.Center) * Scale;
    Result.HalfSize *= Scale;
    Result.Rotation += Base.Rotation - Open.Rotation;
    Result.Color = Base.Color;
    Result.Emission = Base.Emission;
    return Result;
}

static bool AreEyesEqual(const FTerSugetEyeSettings& A, const FTerSugetEyeSettings& B)
{
    if (A.ContourPoints.Num() != B.ContourPoints.Num()) return false;
    for (int32 Index = 0; Index < A.ContourPoints.Num(); ++Index)
    {
        const FTerSugetContourPoint& From = A.ContourPoints[Index];
        const FTerSugetContourPoint& To = B.ContourPoints[Index];
        if (From.Position != To.Position || From.Incoming != To.Incoming
            || From.Outgoing != To.Outgoing)
            return false;
    }
    return A.AtlasFrame == B.AtlasFrame && A.Center == B.Center && A.HalfSize == B.HalfSize
        && A.Rotation == B.Rotation && A.Color == B.Color && A.Emission == B.Emission;
}

bool UTerSugetFaceComponent::UsesTextureAtlas() const
{
    return PoseLibrary && PoseLibrary->bUseTextureAtlas;
}
