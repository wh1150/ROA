#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerSugetFaceTypes.h"
#include "TerSugetFaceComponent.generated.h"

class UMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

// 신규 SDF 얼굴 전용 컴포넌트. 기존 아틀라스 구현은 백업 클래스에 보존한다.
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent, DisplayName="Suget Face (SDF)"))
class TERGAME_API UTerSugetFaceComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTerSugetFaceComponent();

    // BP: 바이저 메시. 비어 있으면 지정 슬롯을 가진 소유 액터의 메시를 찾는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Material")
    TObjectPtr<UMeshComponent> FaceMesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Material")
    FName MaterialSlot = TEXT("MI_EmoRobot_GlassVisor");

    // BP: 신규 SDF 머티리얼/인스턴스. 에셋 경로는 코드에서 지정하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Material")
    TObjectPtr<UMaterialInterface> FaceMaterial;

    // BP: UV의 가로/세로 길이 비율. 곡면의 비선형 UV 왜곡까지 보정하는 값은 아니다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Material",
        meta=(ClampMin="0.0001"))
    float UVAspectRatio = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetLeftEye,
        Category="Face|Eyes")
    FTerSugetEyeSettings LeftEye;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetRightEye,
        Category="Face|Eyes")
    FTerSugetEyeSettings RightEye;

    // BP: 기본 눈 설정 변경 보간 시간. 0이면 즉시 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Eyes",
        meta=(ClampMin="0", Units="s"))
    float InterpolationDuration = 0.12f;

    UFUNCTION(BlueprintCallable, Category="Face|Material")
    bool InitializeFace();

    // 새 요청은 현재 화면에 적용된 눈에서 이어서 보간한다.
    UFUNCTION(BlueprintCallable, Category="Face|Eyes")
    void SetEyeSettings(ETerSugetFaceEye Eye, const FTerSugetEyeSettings& Settings,
        bool bInterpolate = true);

    UFUNCTION(BlueprintSetter, Category="Face|Eyes")
    void SetLeftEye(FTerSugetEyeSettings Settings);

    UFUNCTION(BlueprintSetter, Category="Face|Eyes")
    void SetRightEye(FTerSugetEyeSettings Settings);

    UFUNCTION(BlueprintPure, Category="Face|Material")
    UMaterialInstanceDynamic* GetFaceMaterial() const { return DynamicMaterial; }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

#if WITH_EDITOR
    virtual void PreEditChange(FProperty* PropertyAboutToChange) override;
    virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
    void WriteEyeParameters();

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> DynamicMaterial;

    FTerSugetEyeSettings AppliedEyes[2];
    FTerSugetEyeSettings StartEyes[2];
    FTerSugetEyeSettings TargetEyes[2];
    float EyeElapsed[2] = {0.0f, 0.0f};
    float EyeDuration[2] = {0.0f, 0.0f};
};
