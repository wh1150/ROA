#pragma once

#include "UI/Foundation/TerHUDSurfaceWidget.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/TerPlayerUIMessages.h"
#include "TerHUDNoiseSurfaceWidget.generated.h"

class URetainerBox;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class APawn;
class UCurveFloat;

USTRUCT(BlueprintType)
struct FTerHUDNoiseProfile
{
    GENERATED_BODY()

    // --- 시작 왜곡 강도. 기존 Strength 저장값을 유지하며 1을 초과할 수 있다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(DisplayName="Start Strength", ClampMin="0", UIMax="2"))
    float Strength = 0.22f;

    // --- 종료 왜곡 강도. 시작보다 높으면 증가, 낮으면 감소한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", UIMax="2"))
    float EndStrength = 0.0f;

    // --- 시작→종료 강도로 보간하는 전체 재생 시간(초). 동일 우선 강도 재요청은 시계를 갱신한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.01", Units="s"))
    float Duration = 0.3f;

    // --- X=진행 시간0~1, Y=시작→종료 진행률0~1. None이면 선형이며 시작/끝은 보장한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    TObjectPtr<UCurveFloat> Curve;
};

// --- BP HUD Surface의 내용 전체에 노이즈·사망 연출을 적용한다. 등록·배치·레이어는 BP가 소유한다.
UCLASS()
class TERGAME_API UTerHUDNoiseSurfaceWidget : public UTerHUDSurfaceWidget
{
    GENERATED_BODY()

public:
    UTerHUDNoiseSurfaceWidget(const FObjectInitializer& ObjectInitializer);

    // --- BP 연출/미리보기 요청도 소유 Pawn을 포함한 동일 메시지 라우터 경로로 전달한다.
    UFUNCTION(BlueprintCallable, Category="HUD|Noise")
    void RequestNoise(ETerHUDNoiseEvent Event);

    // --- 쉴드가 남아 있는 피격의 강도와 시간. 기존 Hit Noise 저장값을 유지한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Noise", meta=(DisplayName="Shielded Hit Noise"))
    FTerHUDNoiseProfile HitNoise;

    // --- 쉴드가 없는 상태에서 실제 체력 피해를 받은 피격의 강도와 시간.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Noise")
    FTerHUDNoiseProfile UnshieldedHitNoise;

    // --- 쉴드 완전 파괴의 중간 강도 연출.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Noise")
    FTerHUDNoiseProfile ShieldBreakNoise;

    // --- 사망 노이즈. 다른 노이즈와 동일한 시작·종료·기간·커브 프로필을 사용한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Noise")
    FTerHUDNoiseProfile DeathNoise;

    // --- 사망 메시지 후 HUD·락온을 유지한 뒤 소멸 점멸을 시작하기까지의 대기 시간(초).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Death", meta=(ClampMin="0", Units="s"))
    float DeathBlinkDelay = 0.5f;

    // --- 대기 이후 HUD·락온 전체가 점멸하며 사라지는 시간(초). 0이면 대기 직후 숨긴다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Death", meta=(ClampMin="0", Units="s"))
    float DeathBlinkDuration = 0.45f;

    // --- 사망 종료 연출의 점멸 횟수. 공통 UI 블링크 함수를 사용한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Death", meta=(ClampMin="1"))
    int32 DeathBlinkCount = 3;

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
    friend class FTerHUDDeathPresentationTest;

    void HandleNoise(FGameplayTag Channel, const FTerHUDNoiseMessage& Message);
    const FTerHUDNoiseProfile& GetNoiseProfile(ETerHUDNoiseEvent Event) const;
    void StartNoise(const FTerHUDNoiseProfile& Profile);
    void UpdateNoise(float DeltaTime);
    float GetNoiseStrength() const;
    void StopNoise();

    void UpdateDeathBlink(float DeltaTime);
    void ResetDeathPresentation();

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> NoiseMID;

    UPROPERTY(Transient)
    FTerHUDNoiseProfile ActiveProfile;

    FGameplayMessageListenerHandle NoiseListener;
    float Elapsed = 0.0f;
    float ActiveStrength = 0.0f;
    float ActiveDuration = 0.0f;

    // --- Pawn 교체 시 사망 표시를 초기화한다. 게임플레이 객체의 수명을 연장하지 않는다.
    TWeakObjectPtr<APawn> PresentationPawn;
    ESlateVisibility ShownDeathHUDVisibility = ESlateVisibility::SelfHitTestInvisible;
    float DeathElapsed = 0.0f;
    bool bDeathStarted = false;
    bool bDeathComplete = false;
};

