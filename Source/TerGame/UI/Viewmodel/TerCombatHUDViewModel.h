#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "MVVMViewModelBase.h"
#include "TerCombatHUDViewModel.generated.h"

class APlayerController;
struct FTerPlayerAttackStartedMessage;

// --- 공격 메시지로 HUD 표시 상태와 마지막 공격 이후의 숨김 타이머를 관리한다.
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerCombatHUDViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    // --- HUD 소유 플레이어를 구독한다. HideDelay는 마지막 공격부터 숨기기까지의 초 단위 시간.
    UFUNCTION(BlueprintCallable, Category="Combat HUD")
    bool StartListening(APlayerController* PlayerController, float HideDelay = 5.0f);

    // --- HUD Destruct에서 구독과 대기 중인 타이머를 해제한다.
    UFUNCTION(BlueprintCallable, Category="Combat HUD")
    void StopListening();

    // --- 공격 시 1, 대기 만료 시 0으로 0.2초 동안 전환한다. HUD Render Opacity에 바인딩한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Combat HUD")
    float HUDOpacity = 0.0f;

protected:
    virtual void BeginDestroy() override;

private:
    friend class FTerCombatHUDViewModelTest;

    static constexpr float FadeDuration = 0.2f;

    void HandleAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message);
    void HideHUD();
    void SetHUDVisible(bool bVisible);
    bool TickHUDOpacity(float DeltaTime);

    TWeakObjectPtr<APlayerController> OwnerController;
    TWeakObjectPtr<UWorld> TimerWorld;
    FGameplayMessageListenerHandle AttackListener;
    FTimerHandle HideTimer;
    FTSTicker::FDelegateHandle FadeHandle;
    float TargetOpacity = 0.0f;
    float HideDelaySeconds = 5.0f;
};
