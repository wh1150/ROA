#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerSugetFaceBackupComponent.generated.h"

class UMeshComponent;
class UMaterialInstanceDynamic;

UENUM(BlueprintType)
enum class ETerSugetEyeExpression : uint8
{
    Neutral,
    Closed,
    Happy,
    Angry,
    Sad,
    Surprised,
    Suspicious,
    Transition
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
    FTerSugetEyeExpressionChanged, ETerSugetEyeExpression, Expression);

// 얼굴 슬롯의 MID만 변경한다. 눈 제어가 입 머티리얼 파라미터에 영향을 주지 않는다.
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent, DisplayName="Suget Face Backup (Atlas)"))
class TERGAME_API UTerSugetFaceBackupComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTerSugetFaceBackupComponent();

    // BP에서 얼굴 메시를 지정한다. 미지정 시 얼굴 슬롯을 가진 메시를 자동으로 찾는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Material")
    TObjectPtr<UMeshComponent> FaceMesh;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Material")
    FName MaterialSlot = TEXT("MI_EmoRobot_GlassVisor");

    // BP Set 노드와 PIE Details에서 변경하면 표정에 반영한다. 기본값은 시작 표정이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetCurrentExpression,
        Category="Face|Eyes")
    ETerSugetEyeExpression CurrentExpression = ETerSugetEyeExpression::Neutral;

    // BP에서 실제 표정 적용 완료를 구독한다. 전환 표정이 끝난 후 전달된다.
    UPROPERTY(BlueprintAssignable, Category="Face|Eyes")
    FTerSugetEyeExpressionChanged OnEyeExpressionChanged;

    // BP에서 표정 변경 도중 보여줄 눈을 선택한다. Closed는 감았다 새 표정으로 열린다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Eyes")
    ETerSugetEyeExpression TransitionExpression = ETerSugetEyeExpression::Closed;

    // BP에서 전환 표정 표시 시간을 조절한다. 0이면 즉시 표정 변경.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Eyes",
        meta=(ClampMin="0", Units="s"))
    float TransitionDuration = 0.08f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Blink")
    bool bAutoBlink = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Blink",
        meta=(ClampMin="0.1", Units="s"))
    float MinBlinkInterval = 2.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Blink",
        meta=(ClampMin="0.1", Units="s"))
    float MaxBlinkInterval = 5.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Blink",
        meta=(ClampMin="0.02", Units="s"))
    float BlinkDuration = 0.14f;

    UFUNCTION(BlueprintCallable, Category="Face|Eyes")
    void SetEyeExpression(ETerSugetEyeExpression Expression, bool bShowTransition = true);

    UFUNCTION(BlueprintSetter, Category="Face|Eyes")
    void SetCurrentExpression(ETerSugetEyeExpression Expression);

    UFUNCTION(BlueprintCallable, Category="Face|Blink")
    void Blink();

    UFUNCTION(BlueprintPure, Category="Face|Material")
    UMaterialInstanceDynamic* GetFaceMaterial() const { return FaceMaterial; }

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
    void ApplyExpression();
    void ScheduleBlink();

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> FaceMaterial;

    ETerSugetEyeExpression PendingExpression = ETerSugetEyeExpression::Neutral;
    bool bHasRequestedExpression = false;
    FTimerHandle BlinkTimer;
    FTimerHandle TransitionTimer;
    float BlinkElapsed = 0.0f;
};
