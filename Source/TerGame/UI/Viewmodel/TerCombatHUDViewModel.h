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
struct FTerLockOnTargetChangedMessage;

// --- 공격·HP 변경 시 HUD를 표시하고 락온 중에는 유지한다. 해제 후 비활성 대기를 적용한다.
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerCombatHUDViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    // --- 소유 플레이어를 구독한다. HideDelay는 마지막 공격·HP 변경·락온 해제 후 숨김 대기(초).
    UFUNCTION(BlueprintCallable, Category="Combat HUD")
    bool StartListening(APlayerController* PlayerController, float HideDelay = 5.0f);

    // --- HUD Destruct에서 구독과 대기 중인 타이머를 해제한다.
    UFUNCTION(BlueprintCallable, Category="Combat HUD")
    void StopListening();

    // --- 공격·HP 변경·락온 시 1, 락온 해제 후 대기 만료 시 0으로 0.2초 전환한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Combat HUD")
    float HUDOpacity = 0.0f;

protected:
    virtual void BeginDestroy() override;

private:
    friend class FTerCombatHUDViewModelTest;

    static constexpr float FadeDuration = 0.2f;

    void HandleAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message);
    void HandleHealthChanged(FGameplayTag Channel, const FTerPlayerUIHealthMessage& Message);
    void HandleLockOnChanged(FGameplayTag Channel, const FTerLockOnTargetChangedMessage& Message);
    void SetLockOnActive(bool bActive);
    void ShowHUDAndResetTimer();
    void HideHUD();
    void SetHUDVisible(bool bVisible);
    bool TickHUDOpacity(float DeltaTime);

    TWeakObjectPtr<APlayerController> OwnerController;
    TWeakObjectPtr<UWorld> TimerWorld;
    FGameplayMessageListenerHandle AttackListener;
    FGameplayMessageListenerHandle HealthListener;
    FGameplayMessageListenerHandle LockOnListener;
    TWeakObjectPtr<ATerPlayerState> HealthSource;
    float LastHP = 0.0f;
    bool bHasHealthSnapshot = false;
    bool bLockOnActive = false;
    FTimerHandle HideTimer;
    FTSTicker::FDelegateHandle FadeHandle;
    float TargetOpacity = 0.0f;
    float HideDelaySeconds = 5.0f;
};
