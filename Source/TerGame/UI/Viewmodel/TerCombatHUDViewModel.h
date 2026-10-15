#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "MVVMViewModelBase.h"
#include "TerCombatHUDViewModel.generated.h"

class APlayerController;
class ATerPlayerState;
struct FTerPlayerAttackStartedMessage;
struct FTerPlayerUIHealthMessage;

// --- 공격·HP 변경 메시지로 HUD 표시와 마지막 이벤트 이후의 숨김 타이머를 관리한다.
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerCombatHUDViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    // --- 소유 플레이어를 구독한다. HideDelay는 마지막 공격·HP 변경부터 숨기기까지의 시간(초).
    UFUNCTION(BlueprintCallable, Category="Combat HUD")
    bool StartListening(APlayerController* PlayerController, float HideDelay = 5.0f);

    // --- HUD Destruct에서 구독과 대기 중인 타이머를 해제한다.
    UFUNCTION(BlueprintCallable, Category="Combat HUD")
    void StopListening();

    // --- 공격·HP 변경 시 1, 대기 만료 시 0으로 0.2초 전환한다. HUD Render Opacity에 바인딩한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Combat HUD")
    float HUDOpacity = 0.0f;

protected:
    virtual void BeginDestroy() override;

private:
    friend class FTerCombatHUDViewModelTest;

    static constexpr float FadeDuration = 0.2f;

    void HandleAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message);
    void HandleHealthChanged(FGameplayTag Channel, const FTerPlayerUIHealthMessage& Message);
    void ShowHUDAndResetTimer();
    void HideHUD();
    void SetHUDVisible(bool bVisible);
    bool TickHUDOpacity(float DeltaTime);

    TWeakObjectPtr<APlayerController> OwnerController;
    TWeakObjectPtr<UWorld> TimerWorld;
    FGameplayMessageListenerHandle AttackListener;
    FGameplayMessageListenerHandle HealthListener;
    TWeakObjectPtr<ATerPlayerState> HealthSource;
    float LastHP = 0.0f;
    bool bHasHealthSnapshot = false;
    FTimerHandle HideTimer;
    FTSTicker::FDelegateHandle FadeHandle;
    float TargetOpacity = 0.0f;
    float HideDelaySeconds = 5.0f;
};
