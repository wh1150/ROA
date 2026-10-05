#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerSugetFaceTypes.h"
#include "TerSugetFaceComponent.generated.h"

class UMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTerSugetFaceLibrary;
class UTerSugetFaceAnimation;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTerSugetExpressionPresetChanged,
    FName, ExpressionName);

// --- 신규 SDF 얼굴 전용 컴포넌트. 기존 아틀라스 구현은 백업 클래스에 보존한다.
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent, DisplayName="Suget Face (SDF)"))
class TERGAME_API UTerSugetFaceComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTerSugetFaceComponent();

    // --- 공개 BP 설정 --------------------------------------------------------------------------------

    // --- BP: 바이저 메시. 비어 있으면 지정 슬롯을 가진 소유 액터의 메시를 찾는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Material")
    TObjectPtr<UMeshComponent> FaceMesh;

    // --- BP: 얼굴을 표시할 메시의 머티리얼 슬롯 이름. 머티리얼 에셋 이름과 구분한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Material")
    FName MaterialSlot = TEXT("MI_EmoRobot_GlassVisor");

    // --- BP: 신규 SDF 머티리얼/인스턴스. 에셋 경로는 코드에서 지정하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Material")
    TObjectPtr<UMaterialInterface> FaceMaterial;

    // --- BP: UV의 가로/세로 길이 비율. 곡면의 비선형 UV 왜곡까지 보정하는 값은 아니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Material",
        meta=(ClampMin="0.0001"))
    float UVAspectRatio = 1.0f;

    // --- BP: 화면 왼쪽 눈의 목표 설정. 런타임 BP 변경은 Setter를 통해 보간한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetLeftEye,
        Category="Face|Eyes")
    FTerSugetEyeSettings LeftEye;

    // --- BP: 화면 오른쪽 눈의 목표 설정. 런타임 BP 변경은 Setter를 통해 보간한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetRightEye,
        Category="Face|Eyes")
    FTerSugetEyeSettings RightEye;

    // --- BP: 기본 눈 설정 변경 보간 시간. 0이면 즉시 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Eyes",
        meta=(ClampMin="0", Units="s"))
    float InterpolationDuration = 0.12f;

    // --- BP: 이름별 좌우 눈 프리셋. BP 기본값은 BP에, 배치 액터 설정은 맵에 저장한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Presets")
    TMap<FName, FTerSugetFacePreset> ExpressionPresets;

    // --- BP: 공유 포즈 에셋. 같은 이름은 라이브러리를 우선하고 기존 목록은 그대로 보존한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Presets")
    TObjectPtr<UTerSugetFaceLibrary> PoseLibrary;

    // --- BP: 등록된 이름을 선택하면 표정을 적용한다. 런타임 변경은 기본 시간으로 보간한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetPresetName,
        Category="Face|Presets", meta=(GetOptions="GetExpressionPresetNames"))
    FName PresetName;

    // --- BP: 새 프리셋 저장 이름. 비어 있으면 현재 선택한 Preset Name을 갱신한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Presets")
    FName NewPresetName;

    // --- BP: 유효한 프리셋의 목표가 변경되면 알린다. 보간 완료 알림은 아니다.
    UPROPERTY(BlueprintAssignable, Category="Face|Presets")
    FTerSugetExpressionPresetChanged OnExpressionPresetChanged;

    // --- BP: 좌우 시간차를 포함한 8포즈 전체 재생 길이. FPS와 별도로 중복 설정하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Blink",
        meta=(ClampMin="0.001", Units="s"))
    float BlinkDuration = 0.2f;

    // --- BP: 기존 프리셋 목록의 A~F 연결. 선택한 항목의 좌우 윤곽을 각각 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Blink")
    FTerSugetBlinkPoses BlinkPoses;

    // --- 주요 공개 함수 --------------------------------------------------------------------------------

    // --- 지정한 메시 슬롯에 MID를 만들고 초기 눈 설정을 적용한다.
    UFUNCTION(BlueprintCallable, Category="Face|Material")
    bool InitializeFace();

    // --- 런타임: 시간차 깜빡임을 시작한다. 재생 중 또는 포즈 누락이면 false로 재시작하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Face|Blink")
    bool Blink();

    // --- 포즈 에셋의 좌우 트랙을 재생한다. 깜빡임 중 요청은 false, 종료 후 현재 표정으로 복귀.
    UFUNCTION(BlueprintCallable, Category="Face|Animation")
    bool PlayFaceAnimation(UTerSugetFaceAnimation* Animation);

    // --- 일시적인 얼굴 애니메이션을 멈추고 현재 표정을 표시한다.
    UFUNCTION(BlueprintCallable, Category="Face|Animation")
    void StopFaceAnimation();

    // --- 깜빡임 진행 여부. 종료하면 현재 표정으로 정확히 복귀한다.
    UFUNCTION(BlueprintPure, Category="Face|Blink")
    bool IsBlinking() const { return bBlinking; }

    // --- 이름에 대응하는 좌우 눈을 적용한다. 이름이 없으면 false이며 현재 눈은 유지한다.
    UFUNCTION(BlueprintCallable, Category="Face|Presets")
    bool SetExpressionByName(FName ExpressionName, bool bInterpolate = true);

    // --- BP 속성 변경도 이름 적용 함수로 전달한다. 없는 이름은 현재 선택과 눈을 유지한다.
    UFUNCTION(BlueprintSetter, Category="Face|Presets")
    void SetPresetName(FName ExpressionName);

    // --- Details 드롭다운에 현재 목록의 이름을 정렬하여 제공한다.
    UFUNCTION(BlueprintPure, Category="Face|Presets")
    TArray<FString> GetExpressionPresetNames() const;

    // --- 현재 Left Eye / Right Eye 목표 설정을 이름으로 저장한다. None은 저장하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Face|Presets")
    bool SaveExpressionPreset(FName ExpressionName);

    // --- 에디터: New Preset Name으로 현재 눈을 저장한다. 이후 BP 또는 맵을 저장한다.
    UFUNCTION(CallInEditor, Category="Face|Presets")
    void SaveCurrentExpressionPreset();

    // --- 새 요청은 현재 화면에 적용된 눈에서 이어서 보간한다.
    UFUNCTION(BlueprintCallable, Category="Face|Eyes")
    void SetEyeSettings(ETerSugetFaceEye Eye, const FTerSugetEyeSettings& Settings,
        bool bInterpolate = true);

    // --- BP 왼쪽 눈 속성 변경을 공통 눈 설정 함수로 전달한다.
    UFUNCTION(BlueprintSetter, Category="Face|Eyes")
    void SetLeftEye(FTerSugetEyeSettings Settings);

    // --- BP 오른쪽 눈 속성 변경을 공통 눈 설정 함수로 전달한다.
    UFUNCTION(BlueprintSetter, Category="Face|Eyes")
    void SetRightEye(FTerSugetEyeSettings Settings);

    // --- 이 봇에 생성된 동적 머티리얼을 반환한다. 초기화 전에는 비어 있다.
    UFUNCTION(BlueprintPure, Category="Face|Material")
    UMaterialInstanceDynamic* GetFaceMaterial() const { return DynamicMaterial; }

protected:
    // --- 주요 실행 흐름 --------------------------------------------------------------------------------

    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

    // --- 종료 및 에디터 보조 함수 --------------------------------------------------------------------------

    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

#if WITH_EDITOR
    virtual void PreEditChange(FProperty* PropertyAboutToChange) override;
    virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
    // --- 비공개 실행 상태 -------------------------------------------------------------------------------

    // --- 각 봇이 개별 소유하는 MID와 좌우 눈의 보간 상태.
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> DynamicMaterial;

    // --- Details가 선택 속성을 먼저 변경해도 마지막으로 적용한 이름을 유지한다.
    FName ActivePresetName;

    // --- 화면에 적용 중인 값, 보간 시작값, 목표값. 인덱스 0은 왼쪽, 1은 오른쪽 눈.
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

    // --- 런타임 애니메이션 에셋과 경과 시간. 에셋 수명은 컴포넌트가 유지한다.
    UPROPERTY(Transient)
    TObjectPtr<UTerSugetFaceAnimation> PlayingAnimation;
    float AnimationElapsed = 0.0f;

    // --- 내부 보조 함수 --------------------------------------------------------------------------------

    // --- 화면에 적용 중인 눈 설정을 MID 파라미터로 전달한다.
    void WriteEyeParameters();

    // --- 현재 표정 위에 일시적인 깜빡임 윤곽을 평가한다. 표정 목표값은 변경하지 않는다.
    FTerSugetEyeSettings EvaluateBlinkEye(int32 EyeIndex) const;

    // --- 기존 목록을 유지하며 선택적인 공유 라이브러리에서 먼저 포즈를 찾는다.
    const FTerSugetFacePreset* FindPose(FName Name) const;
};
