#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "MVVMViewModelBase.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerPlayerCombatViewModel.generated.h"

struct FTerPlayerUIAttackStackMessage;
struct FTerPlayerUIEmptyMessage;
struct FTerPlayerUIBurstProgressMessage;
struct FTerPlayerUIBurstEndedMessage;

// --- 로컬 플레이어의 콤보 입력과 버스트 차지 메시지를 BP 바인딩용 상태로 보관한다.
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerPlayerCombatViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    // --- 같은 라우터에 재호출하면 기존 구독을 유지한다. 성공 시 true를 반환한다.
    UFUNCTION(BlueprintCallable, Category="Player Combat|Source",
        meta=(WorldContext="WorldContextObject"))
    bool StartListening(UObject* WorldContextObject);

    // --- 모든 구독을 해제하고 표시 값을 초기화한다. 위젯 비활성화/Destruct에서 호출한다.
    UFUNCTION(BlueprintCallable, Category="Player Combat|Source")
    void StopListening();

    // --- 메시지에 담긴 입력 순서를 유지한다. AttackStack.Reset 수신 시 비운다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Combat|Combo")
    TArray<ETerAttackInput> AttackInputs;

    // --- 현재 저장된 콤보 입력 개수. 아이콘 개수나 표시 조건에 바인딩한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Combat|Combo")
    int32 AttackInputCount = 0;

    // --- AttackInputs와 같은 순서의 표시 색상. Weak=#1C5C7C, Strong=#7B1A20.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Combat|Combo")
    TArray<FLinearColor> AttackInputColors;

    // --- AttackInputColors의 평균색. 입력이 없으면 투명이다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Combat|Combo")
    FLinearColor AttackInputBlendColor = FLinearColor::Transparent;

    // --- 차지 시작부터 종료까지 true다. 차지가 완료되어도 종료 메시지 전까지 유지한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Combat|Burst")
    bool bIsBurstCharging = false;

    // --- bIsBurstCharging 전환 시 0.2초 동안 0~1로 페이드한다. 차지 UI의 RenderOpacity에 바인딩한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Combat|Burst")
    float BurstOpacity = 0.0f;

    // --- 차지 진행률 0~1. 시작/종료 시 0이며 ProgressBar Percent에 직접 바인딩할 수 있다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Combat|Burst")
    float BurstChargeProgress = 0.0f;

    // --- 마지막 차지 종료의 실행 결과. 취소 시 false, 다음 차지 시작 시 false로 초기화한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Combat|Burst")
    bool bBurstExecuted = false;

protected:
    virtual void BeginDestroy() override;

private:
    // --- 차지 표시의 고정 페이드 시간(초).
    static constexpr float BurstFadeDuration = 0.2f;

    // --- 콤보 입력에 대응하는 HUD 표시 색상.
    static FLinearColor GetAttackInputColor(ETerAttackInput Input);

    void ResetState();
    void SetAttackInputs(const TArray<ETerAttackInput>& Inputs);
    void SetBurstCharging(bool bCharging);
    bool TickBurstOpacity(float DeltaTime);
    void HandleAttackStackChanged(FGameplayTag Channel, const FTerPlayerUIAttackStackMessage& Message);
    void HandleAttackStackReset(FGameplayTag Channel, const FTerPlayerUIEmptyMessage& Message);
    void HandleBurstStarted(FGameplayTag Channel, const FTerPlayerUIEmptyMessage& Message);
    void HandleBurstProgress(FGameplayTag Channel, const FTerPlayerUIBurstProgressMessage& Message);
    void HandleBurstEnded(FGameplayTag Channel, const FTerPlayerUIBurstEndedMessage& Message);

    TWeakObjectPtr<UGameplayMessageSubsystem> MessageSubsystem;
    TWeakObjectPtr<UWorld> AnimationWorld;
    TArray<FGameplayMessageListenerHandle> Listeners;
    FTSTicker::FDelegateHandle BurstFadeHandle;
};
