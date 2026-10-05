#include "Character/Suget/TerSugetFaceComponent.h"
#include "Character/Suget/TerSugetFaceLibrary.h"

#include "Components/MeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UnrealType.h"

static bool AreEyesEqual(const FTerSugetEyeSettings& A, const FTerSugetEyeSettings& B);
static FTerSugetEyeSettings BlendEye(const FTerSugetEyeSettings& Start,
    const FTerSugetEyeSettings& Target, float Alpha);
static FTerSugetEyeSettings PlaceBlinkPose(const FTerSugetEyeSettings& Base,
    const FTerSugetEyeSettings& Open, const FTerSugetEyeSettings& Pose);

// -------------------- 생성 및 공개 제어 --------------------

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
    if (DynamicMaterial) return true;

    if (!FaceMaterial || !GetOwner())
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
    DynamicMaterial = FaceMesh->CreateDynamicMaterialInstance(Slot, FaceMaterial);

    if (!DynamicMaterial) return false;

    // 현재값과 목표값을 맞춰 초기 얼굴을 즉시 표시하고 보간 Tick은 꺼 둔다.
    AppliedEyes[0] = LeftEye;
    AppliedEyes[1] = RightEye;

    TargetEyes[0] = LeftEye;
    TargetEyes[1] = RightEye;

    EyeDuration[0] = EyeDuration[1] = 0.0f;
    SetComponentTickEnabled(false);
    WriteEyeParameters();

    return true;
}

bool UTerSugetFaceComponent::SetExpressionByName(FName ExpressionName, bool bInterpolate)
{
    const FTerSugetFacePreset* Preset = FindPose(ExpressionName);
    if (!Preset || ExpressionName.IsNone()) return false;

    const bool bChanged = ActivePresetName != ExpressionName
        || !AreEyesEqual(LeftEye, Preset->LeftEye) || !AreEyesEqual(RightEye, Preset->RightEye);
    PresetName = ExpressionName;
    ActivePresetName = ExpressionName;
    // 눈별 요청으로 저장된 좌우 위치를 유지하고 기존 보간을 그대로 사용한다.
    SetEyeSettings(ETerSugetFaceEye::Left, Preset->LeftEye, bInterpolate);
    SetEyeSettings(ETerSugetFaceEye::Right, Preset->RightEye, bInterpolate);
    // 동일 목표의 반복 호출은 보간을 재시작하거나 변경 이벤트를 반복 발생시키지 않는다.
    if (bChanged) OnExpressionPresetChanged.Broadcast(ExpressionName);
    return true;
}

bool UTerSugetFaceComponent::Blink()
{
    if (!HasBegunPlay() || bBlinking || PlayingAnimation) return false;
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
    ActiveBlinkDuration = FMath::Max(0.001f, BlinkDuration);
    BlinkElapsed = 0.0f;
    bBlinking = true;
    SetComponentTickEnabled(true);
    return true;
}

const FTerSugetFacePreset* UTerSugetFaceComponent::FindPose(FName Name) const
{
    if (PoseLibrary)
    {
        if (const FTerSugetFacePreset* Pose = PoseLibrary->Poses.Find(Name)) return Pose;
    }
    return ExpressionPresets.Find(Name);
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
    PlayingAnimation = Animation;
    AnimationElapsed = 0.0f;
    WriteEyeParameters();
    SetComponentTickEnabled(true);
    return true;
}

void UTerSugetFaceComponent::StopFaceAnimation()
{
    PlayingAnimation = nullptr;
    WriteEyeParameters();
    SetComponentTickEnabled(bBlinking || EyeDuration[0] > 0.0f || EyeDuration[1] > 0.0f);
}

void UTerSugetFaceComponent::SetPresetName(FName ExpressionName)
{
    if (ExpressionName.IsNone())
    {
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

bool UTerSugetFaceComponent::SaveExpressionPreset(FName ExpressionName)
{
    if (ExpressionName.IsNone()) return false;

#if WITH_EDITOR
    // 에디터에서 변경한 목록은 해당 BP/맵 패키지의 저장 대상으로 표시한다.
    if (!GetWorld() || !GetWorld()->IsGameWorld()) Modify();
#endif

    FTerSugetFacePreset& Preset = ExpressionPresets.FindOrAdd(ExpressionName);
    Preset.LeftEye = LeftEye;
    Preset.RightEye = RightEye;
    return true;
}

void UTerSugetFaceComponent::SaveCurrentExpressionPreset()
{
    SaveExpressionPreset(NewPresetName.IsNone() ? PresetName : NewPresetName);
}

void UTerSugetFaceComponent::SetEyeSettings(ETerSugetFaceEye Eye,
    const FTerSugetEyeSettings& Settings, bool bInterpolate)
{
    // 선택한 눈만 갱신한다. Both이면 좌우 눈 모두 같은 요청을 받는다.
    const int32 First = Eye == ETerSugetFaceEye::Right ? 1 : 0;
    const int32 Last = Eye == ETerSugetFaceEye::Left ? 0 : 1;
    for (int32 Index = First; Index <= Last; ++Index)
    {
        // 같은 목표의 반복 요청은 보간 시간을 다시 시작하지 않는다.
        if (DynamicMaterial && bInterpolate && AreEyesEqual(TargetEyes[Index], Settings)) continue;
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
        SetComponentTickEnabled(PlayingAnimation || bBlinking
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

// -------------------- 주요 실행 흐름 --------------------

void UTerSugetFaceComponent::BeginPlay()
{
    Super::BeginPlay();
    // 저장된 선택을 먼저 적용하여 시작 시 기본 눈으로 되돌아가지 않게 한다.
    SetExpressionByName(PresetName, false);
    InitializeFace();
}

void UTerSugetFaceComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    bool bMoving = false;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        if (EyeDuration[Index] <= 0.0f) continue;
        EyeElapsed[Index] += DeltaTime;
        const float Progress = FMath::Clamp(EyeElapsed[Index] / EyeDuration[Index], 0.0f, 1.0f);
        const FTerSugetEyeSettings& Target = TargetEyes[Index];
        // Smoothstep로 시작과 끝을 완화하고, 종료 프레임에는 목표값을 정확히 적용한다.
        const float Alpha = Progress * Progress * (3.0f - 2.0f * Progress);
        AppliedEyes[Index] = Progress >= 1.0f ? Target : BlendEye(StartEyes[Index], Target, Alpha);
        if (Progress >= 1.0f)
        {
            EyeDuration[Index] = 0.0f;
        }
        else
        {
            bMoving = true;
        }
    }
    // 포즈 표에 이미 좌우 시간차가 있다. 추가 지연 없이 전체 길이 하나로 평가한다.
    if (bBlinking)
    {
        BlinkElapsed += DeltaTime;
        bBlinking = BlinkElapsed < ActiveBlinkDuration;
    }
    if (PlayingAnimation)
    {
        AnimationElapsed += DeltaTime;
        if (AnimationElapsed >= FMath::Max(0.001f, PlayingAnimation->Duration))
        {
            PlayingAnimation = nullptr;
        }
    }
    WriteEyeParameters();
    // 표정 보간과 일시적인 깜빡임이 모두 끝나면 불필요한 Tick을 멈춘다.
    SetComponentTickEnabled(bMoving || bBlinking || PlayingAnimation);
}

// -------------------- 내부 머티리얼 처리 및 종료 --------------------

void UTerSugetFaceComponent::WriteEyeParameters()
{
    if (!DynamicMaterial) return;

    DynamicMaterial->SetScalarParameterValue(TEXT("UVAspectRatio"),
        FMath::Max(0.0001f, UVAspectRatio));

    FTerSugetFacePreset Animated;
    Animated.LeftEye = AppliedEyes[0];
    Animated.RightEye = AppliedEyes[1];
    if (PlayingAnimation)
    {
        const FTerSugetFacePreset Base = Animated;
        PlayingAnimation->Evaluate(AnimationElapsed, Base, Animated);
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        // 좌우 접두사로 머티리얼 파라미터를 나누어 각 눈을 독립 제어한다.
        const FString Prefix = Index == 0 ? TEXT("LeftEye") : TEXT("RightEye");
        const FTerSugetEyeSettings Eye = PlayingAnimation
            ? (Index == 0 ? Animated.LeftEye : Animated.RightEye) : EvaluateBlinkEye(Index);
        DynamicMaterial->SetVectorParameterValue(FName(Prefix + TEXT("Center")),
            FLinearColor(Eye.Center.X, Eye.Center.Y, 0.0f, 0.0f));
        DynamicMaterial->SetVectorParameterValue(FName(Prefix + TEXT("HalfSize")),
            FLinearColor(FMath::Max(0.0001, Eye.HalfSize.X),
                FMath::Max(0.0001, Eye.HalfSize.Y), 0.0f, 0.0f));
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("Rotation")), Eye.Rotation);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("CornerRadius")),
            FMath::Max(0.0f, Eye.CornerRadius));
        // 윤곽 옵션도 좌우별로 기록하며 거리값 보간으로 형태가 이어지게 한다.
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("OvalBlend")),
            Eye.OvalBlend);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("TopTaper")),
            Eye.TopTaper);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("BottomTaper")),
            Eye.BottomTaper);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("CurveBlend")),
            Eye.CurveBlend);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("CurveBend")),
            Eye.CurveBend);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("CurveThickness")),
            Eye.CurveThickness);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("UpperLidHeight")),
            Eye.UpperLidHeight);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("UpperLidTilt")),
            Eye.UpperLidTilt);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("UpperLidCurve")),
            Eye.UpperLidCurve);
        DynamicMaterial->SetVectorParameterValue(FName(Prefix + TEXT("Color")), Eye.Color);
        DynamicMaterial->SetScalarParameterValue(FName(Prefix + TEXT("Emission")),
            FMath::Max(0.0f, Eye.Emission));
    }
}

void UTerSugetFaceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bBlinking = false;
    PlayingAnimation = nullptr;
    SetComponentTickEnabled(false);
    DynamicMaterial = nullptr;
    Super::EndPlay(EndPlayReason);
}

// -------------------- 에디터 속성 변경 처리 --------------------

#if WITH_EDITOR
void UTerSugetFaceComponent::PreEditChange(FProperty* PropertyAboutToChange)
{
    // 프리셋 편집은 에디터 미리보기와 실행 중 MID를 재생성하지 않고 직접 반영한다.
    if (PropertyAboutToChange)
    {
        const FName Name = PropertyAboutToChange->GetFName();
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, PresetName)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, PoseLibrary)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, ExpressionPresets)) return;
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
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, NewPresetName)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, BlinkDuration)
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
        ? PropertyChangedEvent.MemberProperty->GetFName() : PropertyChangedEvent.GetPropertyName();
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
        // 저장 이름 편집은 실행 중인 얼굴을 재생성할 이유가 없다.
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, NewPresetName)) return;
        if (Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, BlinkDuration)
            || Name == GET_MEMBER_NAME_CHECKED(UTerSugetFaceComponent, BlinkPoses)) return;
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

// -------------------- 내부 비교 및 보간 보조 함수 --------------------

FTerSugetEyeSettings UTerSugetFaceComponent::EvaluateBlinkEye(int32 EyeIndex) const
{
    const FTerSugetEyeSettings& Base = AppliedEyes[EyeIndex];
    if (!bBlinking) return Base;
    static const int32 Sequence[2][8] = {{0, 0, 1, 2, 3, 4, 5, 0},
        {0, 1, 2, 3, 4, 5, 0, 0}};
    const float Frame = FMath::Clamp(BlinkElapsed / ActiveBlinkDuration * 8.0f, 0.0f, 7.0f);
    const int32 First = FMath::FloorToInt(Frame);
    const int32 Last = FMath::Min(First + 1, 7);
    const float Progress = Frame - First;
    const float Alpha = Progress * Progress * (3.0f - 2.0f * Progress);
    const int32 FirstPose = Sequence[EyeIndex][First];
    const int32 LastPose = Sequence[EyeIndex][Last];
    const FTerSugetEyeSettings& Open = EyeIndex == 0
        ? BlinkPoseSnapshots[0].LeftEye : BlinkPoseSnapshots[0].RightEye;
    const FTerSugetEyeSettings& Start = EyeIndex == 0
        ? BlinkPoseSnapshots[FirstPose].LeftEye : BlinkPoseSnapshots[FirstPose].RightEye;
    const FTerSugetEyeSettings& End = EyeIndex == 0
        ? BlinkPoseSnapshots[LastPose].LeftEye : BlinkPoseSnapshots[LastPose].RightEye;
    // A는 현재 표정이다. 색상과 위치 기준도 현재 표정에 맞춰 기본 눈으로 돌아가지 않는다.
    return BlendEye(FirstPose == 0 ? Base : PlaceBlinkPose(Base, Open, Start),
        LastPose == 0 ? Base : PlaceBlinkPose(Base, Open, End), Alpha);
}

static FTerSugetEyeSettings PlaceBlinkPose(const FTerSugetEyeSettings& Base,
    const FTerSugetEyeSettings& Open, const FTerSugetEyeSettings& Pose)
{
    FTerSugetEyeSettings Result = Pose;
    const FVector2D Scale(Base.HalfSize.X / FMath::Max(0.0001, Open.HalfSize.X),
        Base.HalfSize.Y / FMath::Max(0.0001, Open.HalfSize.Y));
    Result.Center = Base.Center + (Pose.Center - Open.Center) * Scale;
    Result.HalfSize *= Scale;
    Result.CornerRadius *= Scale.Y;
    Result.Rotation += Base.Rotation - Open.Rotation;
    Result.Color = Base.Color;
    Result.Emission = Base.Emission;
    return Result;
}

static bool AreEyesEqual(const FTerSugetEyeSettings& A, const FTerSugetEyeSettings& B)
{
    return A.Center == B.Center && A.HalfSize == B.HalfSize && A.Rotation == B.Rotation
        && A.CornerRadius == B.CornerRadius
        && A.OvalBlend == B.OvalBlend
        && A.TopTaper == B.TopTaper
        && A.BottomTaper == B.BottomTaper
        && A.CurveBlend == B.CurveBlend
        && A.CurveBend == B.CurveBend
        && A.CurveThickness == B.CurveThickness
        && A.UpperLidHeight == B.UpperLidHeight
        && A.UpperLidTilt == B.UpperLidTilt
        && A.UpperLidCurve == B.UpperLidCurve
        && A.Color == B.Color && A.Emission == B.Emission;
}

static FTerSugetEyeSettings BlendEye(const FTerSugetEyeSettings& Start,
    const FTerSugetEyeSettings& Target, float Alpha)
{
    return UTerSugetFaceAnimation::BlendEyes(Start, Target, Alpha);
}
