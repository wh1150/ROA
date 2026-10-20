#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "TerSugetFaceTypes.h"
#include "TerSugetFaceComponent.generated.h"

class UMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTerSugetFaceLibrary;
class UTerSugetFaceAnimation;
class UCurveFloat;
class UTexture2D;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
    FTerSugetExpressionPresetChanged, FName, ExpressionName);

// --- 컨투어·아틀라스 얼굴의 표정·애니메이션·깜빡임·시선을 평가하여 봇별 MID에 전달한다.
UCLASS(ClassGroup = (Ter), meta = (BlueprintSpawnableComponent, DisplayName = "Suget Face (SDF)"))
class TERGAME_API UTerSugetFaceComponent : public UActorComponent
{
    GENERATED_BODY()

  public:
    UTerSugetFaceComponent();

    // --- 공개 BP 설정 --------------------------------------------------------------------------------

    // --- BP: 8점 컨투어 포즈 라이브러리. Preset Name에서 표정을 선택한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Presets")
    TObjectPtr<UTerSugetFaceLibrary> PoseLibrary;

    // --- BP: 표정 이름을 선택한다. 런타임은 진입 연출 후 최종 포즈, 빠른 요청은 바로 보간한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter = SetPresetName,
        Category = "Face|Presets", meta = (GetOptions = "GetExpressionPresetNames"))
    FName PresetName;

    // --- BP: Expressions가 없는 기존 라이브러리의 감정 깜빡임 간격. 수동 Blink는 갱신하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Presets",
        meta = (ClampMin = "0", Units = "s"))
    float ExpressionBlinkInterval = 0.5f;

    // --- BP: 바이저 메시. 비어 있으면 지정 슬롯을 가진 소유 액터의 메시를 찾는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Material")
    TObjectPtr<UMeshComponent> FaceMesh;

    // --- BP: 얼굴을 표시할 메시의 머티리얼 슬롯 이름. 머티리얼 에셋 이름과 구분한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Material")
    FName MaterialSlot = TEXT("MI_EmoRobot_GlassVisor");

    // --- BP: 바이저 Surface 머티리얼. 컨투어 포즈는 점 파라미터를 지원하는 머티리얼을 지정한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Material",
        meta = (EditCondition = "!UsesTextureAtlas()", EditConditionHides))
    TObjectPtr<UMaterialInterface> FaceMaterial;

    // --- BP: UV의 가로/세로 길이 비율. 곡면의 비선형 UV 왜곡까지 보정하는 값은 아니다.
    UPROPERTY(
        EditAnywhere, BlueprintReadWrite, Category = "Face|Material", meta = (ClampMin = "0.0001"))
    float UVAspectRatio = 1.0f;

    // --- BP: 기본 눈 설정 변경 보간 시간. 0이면 즉시 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Eyes",
        meta = (ClampMin = "0", Units = "s"))
    float InterpolationDuration = 0.12f;

    // --- BP: 좌우 시간차를 포함한 8포즈 전체 재생 길이. FPS와 별도로 중복 설정하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Blink",
        meta = (ClampMin = "0.001", Units = "s"))
    float BlinkDuration = 0.2f;

    // --- BP: 깜빡임에 사용할 A~F 포즈 이름. 라이브러리 Poses의 좌우 윤곽을 읽는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Blink")
    FTerSugetBlinkPoses BlinkPoses;

    // --- BP: 자동 깜빡임 사용. 끄면 다음 예약만 취소하며 진행 중 깜빡임은 마친다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter = SetAutoBlinkEnabled,
        Category = "Face|Blink|Auto")
    bool bAutoBlinkEnabled = true;

    // --- BP: 깜빡임 종료 후 다음 자동 깜빡임까지 최소 간격. 다음 예약부터 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Blink|Auto",
        meta = (ClampMin = "0.1", Units = "s"))
    float AutoBlinkMinInterval = 2.0f;

    // --- BP: 다음 예약 간격을 최소~최대 사이에서 매번 무작위 선택한다. 역전된 범위는 정렬한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Blink|Auto",
        meta = (ClampMin = "0.1", Units = "s"))
    float AutoBlinkMaxInterval = 5.0f;

    // --- BP: 정면 중심에서 이동할 최대 UV 거리. 좌우 눈에 동일한 범위를 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Gaze")
    FVector2D MaxGazeOffset = FVector2D(0.06, 0.04);

    // --- BP: 유한 시선 이동 길이. 0이면 위치를 즉시 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Gaze",
        meta = (ClampMin = "0", Units = "s"))
    float GazeDuration = 0.15f;

    // --- BP: 이동 진행률 커브. X=0~1, Y=0~1. 비어 있으면 Smoothstep을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Gaze")
    TObjectPtr<UCurveFloat> GazeMoveCurve;

    // --- BP: 대상 추적의 반응 시간. 작을수록 빠르며 0이면 즉시 따라간다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Gaze",
        meta = (ClampMin = "0", Units = "s"))
    float GazeTrackingTime = 0.12f;

    // --- BP: 이 각도에서 최대 시선 이동. 대상 방향은 바이저 메시 로컬 축으로 계산한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Gaze",
        meta = (ClampMin = "1", ClampMax = "89", Units = "deg"))
    float GazeTrackingAngle = 45.0f;

    // --- BP: 바이저 로컬 정면 축. 기본값은 메시 +X다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Gaze")
    FVector GazeForwardAxis = FVector::ForwardVector;

    // --- BP: 바이저 로컬 화면 오른쪽 축. 기본값은 메시 +Y다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Gaze")
    FVector GazeRightAxis = FVector::RightVector;

    // --- BP: 바이저 로컬 위쪽 축. 기본값은 메시 +Z다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Gaze")
    FVector GazeUpAxis = FVector::UpVector;

    // --- BP: 도착 시 이동 축으로 수축하고 직교 축으로 늘어나는 강도. 0이면 비활성화한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Gaze|Bounce",
        meta = (ClampMin = "0", ClampMax = "0.45"))
    float GazeBounceStrength = 0.15f;

    // --- BP: 도착 이후 눌렸다가 복원되는 전체 길이.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Gaze|Bounce",
        meta = (ClampMin = "0", Units = "s"))
    float GazeBounceDuration = 0.12f;

    // --- BP: 바운스 진행률별 강도 커브. 양 끝은 0으로 강제하며 비어 있으면 반 사인파다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Gaze|Bounce")
    TObjectPtr<UCurveFloat> GazeBounceCurve;

    // --- BP: 유효한 프리셋의 목표가 변경되면 알린다. 보간 완료 알림은 아니다.
    UPROPERTY(BlueprintAssignable, Category = "Face|Presets")
    FTerSugetExpressionPresetChanged OnExpressionPresetChanged;

    // --- BP: 진입 연출과 좌우 보간을 마쳐 최종 표정을 적용하면 한 번 알린다. 취소된 요청은 제외한다.
    UPROPERTY(BlueprintAssignable, Category = "Face|Presets")
    FTerSugetExpressionPresetChanged OnExpressionApplied;

    // --- BP: 화면 왼쪽 눈의 목표 설정. 런타임 BP 변경은 Setter를 통해 보간한다.
    UPROPERTY(BlueprintReadWrite, BlueprintSetter = SetLeftEye, Category = "Face|Eyes")
    FTerSugetEyeSettings LeftEye;

    // --- BP: 화면 오른쪽 눈의 목표 설정. 런타임 BP 변경은 Setter를 통해 보간한다.
    UPROPERTY(BlueprintReadWrite, BlueprintSetter = SetRightEye, Category = "Face|Eyes")
    FTerSugetEyeSettings RightEye;

    // --- 주요 공개 함수 --------------------------------------------------------------------------------

    // --- 표정별 진입 연출 후 최종 포즈로 전환한다. BlinkBeforeChange=false는 진입을 생략한다.
    UFUNCTION(BlueprintCallable, Category = "Face|Presets")
    bool SetExpressionByName(
        FName ExpressionName, bool bInterpolate = true, bool bBlinkBeforeChange = true);

    // --- BP 속성 변경도 이름 적용 함수로 전달한다. 없는 이름은 현재 선택과 눈을 유지한다.
    UFUNCTION(BlueprintSetter, Category = "Face|Presets")
    void SetPresetName(FName ExpressionName);

    // --- 진입 연출·감정 깜빡임·최종 보간의 진행 여부. 수동 연기 애니메이션은 제외한다.
    UFUNCTION(BlueprintPure, Category = "Face|Presets")
    bool IsExpressionTransitioning() const { return bExpressionPending; }

    // --- 표정·애니메이션·깜빡임·시선·바운스를 모두 합성한 현재 표시 얼굴을 읽는다.
    UFUNCTION(BlueprintPure, Category = "Face|Presets")
    FTerSugetFacePreset GetCurrentPose() const { return GetGazePose(); }

    // --- 선택 눈에 시선을 요청한다. 같은 목표 반복은 재시작하지 않고 이동 중 요청은 이어진다.
    UFUNCTION(BlueprintCallable, Category = "Face|Gaze")
    bool SetGaze(
        const FTerSugetGazeRequest& Request, ETerSugetFaceEye Eye = ETerSugetFaceEye::Both);

    // --- 현재 시선의 UV 오프셋. Both는 두 눈의 평균을 반환한다.
    UFUNCTION(BlueprintPure, Category = "Face|Gaze")
    FVector2D GetGazeOffset(ETerSugetFaceEye Eye = ETerSugetFaceEye::Both) const;

    // --- 런타임: 시간차 깜빡임을 시작한다. 재생 중 또는 포즈 누락이면 false로 재시작하지 않는다.
    UFUNCTION(BlueprintCallable, Category = "Face|Blink")
    bool Blink();

    // --- 깜빡임 진행 여부. 종료하면 현재 표정으로 정확히 복귀한다.
    UFUNCTION(BlueprintPure, Category = "Face|Blink")
    bool IsBlinking() const { return bBlinking; }

    // --- 런타임 자동 깜빡임을 켜거나 끈다. 켜면 새로운 무작위 간격으로 예약한다.
    UFUNCTION(BlueprintSetter, Category = "Face|Blink|Auto")
    void SetAutoBlinkEnabled(bool bEnabled);

    // --- 포즈 에셋의 좌우 트랙을 재생한다. 깜빡임 중 요청은 false, 종료 후 현재 표정으로 복귀.
    UFUNCTION(BlueprintCallable, Category = "Face|Animation")
    bool PlayFaceAnimation(UTerSugetFaceAnimation* Animation);

    // --- 일시적인 얼굴 애니메이션을 멈추고 현재 표정을 표시한다.
    UFUNCTION(BlueprintCallable, Category = "Face|Animation")
    void StopFaceAnimation();

    // --- 지정한 메시 슬롯에 MID를 만들고 초기 눈 설정을 적용한다.
    UFUNCTION(BlueprintCallable, Category = "Face|Material")
    bool InitializeFace();

    // --- 새 요청은 현재 화면에 적용된 눈에서 이어서 보간한다.
    UFUNCTION(BlueprintCallable, Category = "Face|Eyes")
    void SetEyeSettings(
        ETerSugetFaceEye Eye, const FTerSugetEyeSettings& Settings, bool bInterpolate = true);

    // --- BP 왼쪽 눈 속성 변경을 공통 눈 설정 함수로 전달한다.
    UFUNCTION(BlueprintSetter, Category = "Face|Eyes")
    void SetLeftEye(FTerSugetEyeSettings Settings);

    // --- BP 오른쪽 눈 속성 변경을 공통 눈 설정 함수로 전달한다.
    UFUNCTION(BlueprintSetter, Category = "Face|Eyes")
    void SetRightEye(FTerSugetEyeSettings Settings);

    // --- 이 봇에 생성된 동적 머티리얼을 반환한다. 초기화 전에는 비어 있다.
    UFUNCTION(BlueprintPure, Category = "Face|Material")
    UMaterialInstanceDynamic* GetFaceMaterial() const { return DynamicMaterial; }
    // --- Expressions 이름 목록과 None을 정렬하여 반환한다. Expressions가 없으면 포즈 목록이다.
    UFUNCTION(BlueprintPure, Category = "Face|Presets")
    TArray<FString> GetExpressionPresetNames() const;

    // --- 이전 저장 데이터 가져오기 --------------------------------------------------------------------------

    // --- 이전 BP/맵의 포즈를 전용 에디터에서 가져올 때만 읽는다.
    const TMap<FName, FTerSugetFacePreset>& GetLegacyExpressionPresets() const
    {
        return ExpressionPresets;
    }

  protected:
    // --- 주요 실행 흐름 --------------------------------------------------------------------------------

    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

    // --- 종료 및 에디터 보조 함수 --------------------------------------------------------------------------

    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    // --- BP 재생성의 저장값 복원 후 런타임 표정과 MID를 다시 맞춘다.
    virtual void PostApplyToComponent() override;

#if WITH_EDITOR
    virtual void PreEditChange(FProperty* PropertyAboutToChange) override;
    virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

  private:
#if WITH_DEV_AUTOMATION_TESTS
    friend class FTerSugetExpressionTest;
    friend class FTerSugetGazeTest;
    friend class FTerSugetFaceMaterialOutputTest;
#endif
    // --- 비공개 실행 상태 -------------------------------------------------------------------------------

    // --- 봇별 동적 머티리얼. 실제 표정·깜빡임·시선 합성 결과만 파라미터로 기록한다.
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> DynamicMaterial;

    // --- Details가 선택 속성을 먼저 변경해도 마지막으로 적용한 이름을 유지한다.
    FName ActivePresetName;

    // --- 최신 표정 하나만 예약한다. 깜빡임 동안 목표 설정은 LeftEye/RightEye에 보관한다.
    bool bExpressionPending = false;
    bool bWaitingForBlink = false;
    bool bExpressionBlink = false;
    bool bHasExpressionBlinkEnded = false;
    double LastExpressionBlinkEnd = 0.0;

    // --- 시선 합성 전 표정 보간값. 인덱스 0은 화면 왼쪽, 1은 오른쪽 눈이다.
    FTerSugetEyeSettings AppliedEyes[2];
    FTerSugetEyeSettings StartEyes[2];
    FTerSugetEyeSettings TargetEyes[2];
    // --- 각 눈의 경과 시간과 보간 길이. 보간 길이가 0이면 해당 눈은 갱신을 멈춘다.
    float EyeElapsed[2] = {0.0f, 0.0f};
    float EyeDuration[2] = {0.0f, 0.0f};

    // --- 한 번의 깜빡임에 사용할 포즈 복사본과 시간. 재생 중 목록 편집으로 동작이 튀지 않는다.
    FTerSugetFacePreset BlinkPoseSnapshots[6];
    bool bBlinking = false;
    float BlinkElapsed = 0.0f;
    float ActiveBlinkDuration = 0.2f;

    // --- 대기 중에는 컴포넌트 Tick 대신 월드의 단발 타이머를 사용한다.
    FTimerHandle AutoBlinkTimer;

    // --- 런타임 애니메이션 에셋과 경과 시간. 에셋 수명은 컴포넌트가 유지한다.
    UPROPERTY(Transient)
    TObjectPtr<UTerSugetFaceAnimation> PlayingAnimation;
    float AnimationElapsed = 0.0f;

    // --- 진입 연출은 요청 시 화면을 기준으로 평가하며 끝나면 최종 표정으로 연결한다.
    bool bPlayingExpressionEntry = false;
    // --- 루프는 고정된 최종 포즈 기준으로 평가하며 깜빡임 동안 재생 시간을 잠시 멈춘다.
    bool bPlayingExpressionLoop = false;
    bool bHasExpressionRequest = false;
    double LastExpressionRequestTime = 0.0;
    FTerSugetFacePreset EntryStartPose;

    // --- 좌우 독립 시선 상태. 대상은 약한 참조로 보관하여 소멸을 막지 않는다.
    struct FGazeState
    {
        // --- 유한 이동 모드 또는 지속 추적 대상. 약한 참조는 대상의 소멸을 막지 않는다.
        ETerSugetGazeMode Mode = ETerSugetGazeMode::Default;
        TWeakObjectPtr<AActor> Target;

        // --- 기본 표정 중심에 더할 UV 오프셋과 유한 이동의 시작/목표값.
        FVector2D Current = FVector2D::ZeroVector;
        FVector2D Start = FVector2D::ZeroVector;
        FVector2D Goal = FVector2D::ZeroVector;

        // --- 도착 눌림의 이동 축과 추적 최대 거리 비율. 방향은 UV 좌표 기준이다.
        FVector2D ArrivalDirection = FVector2D::ZeroVector;
        float Distance = 1.0f;

        // --- 유한 이동의 초 단위 시간. Duration=0이면 이동 평가를 마친 상태다.
        float Elapsed = 0.0f;
        float Duration = 0.0f;

        // --- 도착 후 바운스 경과 시간과 활성 상태. 지속 추적에서는 사용하지 않는다.
        float BounceElapsed = 0.0f;
        bool bBouncing = false;
    };
    // --- 두 눈의 시선 요청과 진행 시간을 독립적으로 유지한다.
    FGazeState Gaze[2];

    // --- 현재 설정으로 다음 깜빡임을 예약하고, 연출/눈 보간 중에는 자동 실행을 건너뛴다.
    void ScheduleAutoBlink();
    void TryAutoBlink();

    // --- 유한 이동·지속 추적·도착 바운스의 시간을 갱신한다. 표정 원본은 변경하지 않는다.
    void UpdateGaze(float DeltaTime);

    // --- 이동·추적·바운스 중에는 Tick을 유지하고 모든 시선 동작이 끝나면 정지한다.
    bool HasActiveGaze() const;

    // --- 대상 위치를 바이저 로컬 축에 투영하여 최대 이동 타원 안의 UV 오프셋으로 바꾼다.
    FVector2D GetTrackedGaze(const FGazeState& State) const;

    // --- 표정 평가 결과의 복사본에 시선·바운스를 합성한다. 에셋과 기본 보간값은 보존한다.
    FTerSugetFacePreset GetGazePose() const;

    // --- 내부 보조 함수 --------------------------------------------------------------------------------

    // --- Details는 현재 라이브러리의 렌더 방식에 해당하는 머티리얼만 노출한다.
    UFUNCTION()
    bool UsesTextureAtlas() const;

    // --- 최종 표시값이 달라진 파라미터만 전달한다. 반환값은 실제 MID setter 호출 수다.
    int32 WriteEyeParameters();

    // --- 파라미터 이름은 전체 컴포넌트가 공유하고 최초 사용 시 한 번만 생성한다.
    struct FEyeParameterNames
    {
        explicit FEyeParameterNames(const TCHAR* Prefix);
        FName Points[UTerSugetEyeContour::PointCount];
        FName Handles[UTerSugetEyeContour::PointCount];
        FName Center;
        FName HalfSize;
        FName Rotation;
        FName Color;
        FName Emission;
        FName AtlasFrame;
    };

    // --- MID에 마지막으로 전달한 float 값을 비교한다. 첫 0 값도 반드시 전송한다.
    struct FScalarOutput
    {
        float Value = 0.0f;
        bool bWritten = false;
    };
    struct FVectorOutput
    {
        FLinearColor Value = FLinearColor::Black;
        bool bWritten = false;
    };
    struct FEyeMaterialOutput
    {
        FVectorOutput Points[UTerSugetEyeContour::PointCount];
        FVectorOutput Handles[UTerSugetEyeContour::PointCount];
        FVectorOutput Center;
        FVectorOutput HalfSize;
        FVectorOutput Color;
        FScalarOutput Rotation;
        FScalarOutput Emission;
        FScalarOutput AtlasFrame;
    };
    // --- 고정 아틀라스 설정 변경을 감지한다. 에셋의 수명은 이 캐시가 연장하지 않는다.
    struct FAtlasMaterialOutput
    {
        TWeakObjectPtr<UTexture2D> Texture;
        FIntPoint Grid = FIntPoint::ZeroValue;
        FIntPoint TextureSize = FIntPoint::ZeroValue;
        FVector2D ReferenceHalfSize = FVector2D::ZeroVector;
        bool bWritten = false;
    };
    int32 WriteScalarOutput(FName Name, float Value, FScalarOutput& Output);
    int32 WriteVectorOutput(FName Name, const FLinearColor& Value, FVectorOutput& Output);

    // --- MID·라이브러리·렌더 모드 변경 시 출력 캐시 전체를 무효화한다.
    TWeakObjectPtr<UMaterialInstanceDynamic> OutputMaterial;
    TWeakObjectPtr<UTerSugetFaceLibrary> OutputLibrary;
    bool bOutputUsesAtlas = false;
    FScalarOutput OutputUVAspect;
    FEyeMaterialOutput EyeMaterialOutputs[2];
    FAtlasMaterialOutput AtlasMaterialOutput;

    // --- 현재 표정 위에 일시적인 깜빡임 윤곽을 평가한다. 표정 목표값은 변경하지 않는다.
    FTerSugetEyeSettings EvaluateBlinkEye(int32 EyeIndex) const;

    // --- 기존 목록을 유지하며 선택적인 공유 라이브러리에서 먼저 포즈를 찾는다.
    const FTerSugetFacePreset* FindPose(FName Name) const;

    // --- 예약된 최신 표정을 현재 눈에서 보간하고, 완료 이벤트 전에 예약을 해제한다.
    void BeginExpressionInterpolation();

    // --- 최종 포즈 도달을 알리고 다음 자동 깜빡임을 예약한다.
    void CompleteExpression();

    // --- 현재 감정의 루프를 검증하고 시작한다. 수동 Stop은 루프도 종료한다.
    void StartExpressionLoop();

    // --- 시선 합성 전 표정·애니메이션·깜빡임 평가값. 재요청 시 시선의 중복 적용을 막는다.
    FTerSugetFacePreset GetDisplayedPose() const;

    // --- 이전 BP/맵 저장 데이터 보존용. 신규 표정은 전용 에디터에서 작성한다.
    UPROPERTY()
    TMap<FName, FTerSugetFacePreset> ExpressionPresets;
};
