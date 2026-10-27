#pragma once

#include "UI/TerUIRootLayout.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/TerPlayerUIMessages.h"
#include "TerHUDNoiseRootLayout.generated.h"

class URetainerBox;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class APawn;

USTRUCT(BlueprintType)
struct FTerHUDNoiseProfile
{
    GENERATED_BODY()

    // --- 왜곡 강도 0~1. 높을수록 가로 찢김과 순간 누락이 강해진다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1"))
    float Strength = 0.22f;

    // --- 감쇠를 포함한 총 재생 시간(초). 동일 강도 재요청은 마지막 이벤트부터 갱신한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.01", Units="s"))
    float Duration = 0.3f;
};

// --- HUDGroup의 BP Retainer만 처리한다. 메뉴와 모달 계층은 BP에서 바깥에 유지한다.
UCLASS()
class TERGAME_API UTerHUDNoiseRootLayout : public UTerUIRootLayout
{
    GENERATED_BODY()

public:
    UTerHUDNoiseRootLayout(const FObjectInitializer& ObjectInitializer);

    // --- BP 연출/미리보기 요청도 소유 Pawn을 포함한 동일 메시지 라우터 경로로 전달한다.
    UFUNCTION(BlueprintCallable, Category="HUD|Noise")
    void RequestNoise(ETerHUDNoiseEvent Event);

    // --- Texture 매개변수로 HUD 전체 캡처를 받는 UI/AlphaComposite MI.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Noise")
    TObjectPtr<UMaterialInterface> NoiseMaterial;

    // --- 쉴드가 남아 있는 피격의 강도와 시간. 기존 Hit Noise 저장값을 유지한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Noise", meta=(DisplayName="Shielded Hit Noise"))
    FTerHUDNoiseProfile HitNoise;

    // --- 쉴드가 없는 상태에서 실제 체력 피해를 받은 피격의 강도와 시간.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Noise")
    FTerHUDNoiseProfile UnshieldedHitNoise;

    // --- 쉴드 완전 파괴의 중간 강도 연출.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Noise")
    FTerHUDNoiseProfile ShieldBreakNoise;

    // --- 사망 확정의 강한 연출. 지속 중 더 약한 피격은 무시한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD|Noise")
    FTerHUDNoiseProfile DeathNoise;

    // --- 사망 메시지 수신 후 HUD·락온 전체가 점멸하며 사라지는 시간(초). 0이면 즉시 숨긴다.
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
    void StopNoise();

    void UpdateDeathBlink(float DeltaTime);
    void ResetDeathPresentation();

    UPROPERTY(meta=(BindWidget))
    TObjectPtr<URetainerBox> HUDNoiseRetainer;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> NoiseMID;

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

