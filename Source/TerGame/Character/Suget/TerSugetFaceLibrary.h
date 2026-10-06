#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerSugetFaceTypes.h"
#include "TerSugetFaceLibrary.generated.h"

class UTerSugetFaceAnimation;

// --- 표정 하나의 최종 포즈와 그 표정에 진입할 때 재생할 애니메이션.
USTRUCT(BlueprintType)
struct TERGAME_API FTerSugetFaceExpression
{
    GENERATED_BODY()

    // --- BP: 이 라이브러리에서 유지할 최종 포즈 이름.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Expression")
    FName FinalPose;

    // --- BP: 진입 애니메이션. 비어 있으면 현재 얼굴에서 최종 포즈로 보간한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Expression")
    TObjectPtr<UTerSugetFaceAnimation> EntryAnimation;

    // --- BP: 눈을 뜬 표정에서 자동 깜빡임을 허용한다. 수동 Blink와 진입 연출에는 영향이 없다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Expression")
    bool bAllowAutoBlink = true;
};

// --- 이름별 얼굴 포즈를 여러 봇과 얼굴 애니메이션에서 공유한다.
UCLASS(BlueprintType)
class TERGAME_API UTerSugetFaceLibrary : public UDataAsset
{
    GENERATED_BODY()

  public:
    // --- BP: 게임에서 요청할 표정 목록. 중간 포즈는 아래 Poses에 따로 작성한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Expressions")
    TMap<FName, FTerSugetFaceExpression> Expressions;

    // --- BP: 마지막 표정 요청 후 이 간격 이내면 진입 연출을 생략한다. 첫 요청은 허용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Expressions",
        meta = (ClampMin = "0", Units = "s"))
    float EntryAnimationInterval = 0.5f;

    // --- BP: 윤곽 편집기의 UI 미리보기 머티리얼. 기존 봇 머티리얼은 변경하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Contour")
    TObjectPtr<UMaterialInterface> ContourPreviewMaterial;

    // --- BP: 이름별 좌우 눈 설정. 기존 컴포넌트 목록을 편집기에서 복사하여 가져올 수 있다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Poses")
    TMap<FName, FTerSugetFacePreset> Poses;
};

// --- 다음 키로 이동할 때의 형태 보간 방식.
UENUM(BlueprintType)
enum class ETerSugetFaceBlend : uint8
{
    Smooth,
    Linear,
    Hold
};

// --- 눈 트랙의 키. None은 애니메이션 시작 기준 표정을 사용한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerSugetFaceKey
{
    GENERATED_BODY()

    // --- BP: 전체 재생 시간에 대한 초 단위 키 위치. 배열 순서는 평가 결과에 영향이 없다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0", Units = "s"))
    float Time = 0.0f;

    // --- BP: 라이브러리 포즈 이름. None이면 시작 기준 표정으로 복귀한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (GetOptions = "GetPoseNames"))
    FName PoseName;

    // --- BP: 이 키에서 다음 키까지 사용할 보간. Hold는 다음 키 전까지 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    ETerSugetFaceBlend Blend = ETerSugetFaceBlend::Smooth;
};

// --- 좌우 눈 트랙을 시간으로 평가한다. 편집기 스크럽과 런타임 재생에서 같은 함수를 쓴다.
UCLASS(BlueprintType)
class TERGAME_API UTerSugetFaceAnimation : public UDataAsset
{
    GENERATED_BODY()

  public:
    // --- BP: 이 애니메이션의 포즈 원천. 키 이름 드롭다운도 이 목록을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Animation")
    TObjectPtr<UTerSugetFaceLibrary> Library;

    // --- BP: 전체 재생 길이. 키의 Time도 초 단위로 작성한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Animation",
        meta = (ClampMin = "0.001", Units = "s"))
    float Duration = 0.2f;

    // --- BP: 좌우를 별도 키로 작성하여 윙크나 시간차를 만든다. 빈 트랙은 기준 눈을 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Animation")
    TArray<FTerSugetFaceKey> LeftKeys;

    // --- BP: 화면 오른쪽 눈의 키 목록. 왼쪽 눈과 독립적으로 평가한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Animation")
    TArray<FTerSugetFaceKey> RightKeys;

    // --- 같은 시각의 얼굴을 평가한다. 누락된 포즈가 있으면 false이며 출력은 기준 표정이다.
    UFUNCTION(BlueprintPure, Category = "Face|Animation")
    bool Evaluate(float Time, const FTerSugetFacePreset& Base, FTerSugetFacePreset& Result) const;

    // --- 키 편집의 드롭다운에 라이브러리 이름과 기준 표정을 뜻하는 None을 제공한다.
    UFUNCTION(BlueprintPure, Category = "Face|Animation")
    TArray<FString> GetPoseNames() const;

    // --- 모든 눈 필드를 같은 규칙으로 보간하는 공통 평가 함수.
    static FTerSugetEyeSettings BlendEyes(
        const FTerSugetEyeSettings& Start, const FTerSugetEyeSettings& Target, float Alpha);

  protected:
#if WITH_EDITOR
    // --- 전체 길이를 편집하면 키 시간을 같은 비율로 조절한다.
    virtual void PreEditChange(FProperty* PropertyAboutToChange) override;
    virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

  private:
    // --- 에디터 전체 길이 변경 전의 값. 키 시간의 비례 조절에만 사용한다.
    float PreviousDuration = 0.2f;

    // --- 주변 두 키를 찾아 눈 한 개를 평가한다. 시작 키 전에는 기준 눈에서 보간한다.
    bool EvaluateEye(const TArray<FTerSugetFaceKey>& Keys, float Time,
        const FTerSugetEyeSettings& Base, bool bRight, FTerSugetEyeSettings& Result) const;
};
