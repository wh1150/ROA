#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "MVVMViewModelBase.h"
#include "TerPlayerHealthViewModel.generated.h"

class APlayerController;
struct FTerPlayerUIHealthMessage;
struct FTerPlayerUIDashMessage;

// --- 소유 플레이어의 라우터 메시지를 체력 HUD의 FieldNotify 값으로 변환한다.
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerPlayerHealthViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    // --- HUD의 Get Owning Player를 전달한다. 구독 직후 현재 체력도 라우터로 요청한다.
    UFUNCTION(BlueprintCallable, Category="Player Health|Source")
    bool StartListening(APlayerController* PlayerController);

    // --- HUD Destruct에서 호출한다. 구독을 해제하고 표시 값을 초기화한다.
    UFUNCTION(BlueprintCallable, Category="Player Health|Source")
    void StopListening();

    // --- 현재 체력. 소유 플레이어의 GAS 체력 메시지로 갱신한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Health")
    float HP = 0.0f;

    // --- 최대 체력. 비율 계산을 위해 최소 1로 제한한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Health")
    float MaxHP = 1.0f;

    // --- HP / MaxHP의 0~1 비율. ProgressBar Percent에 직접 바인딩한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Health")
    float HPPercent = 0.0f;

    // --- 현재 재생 쉴드. 피해·회복을 포함한 GAS 변경 메시지로 갱신한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Health|Regenerative Armor")
    float RegenerativeArmor = 0.0f;

    // --- 최대 재생 쉴드. 최대값이 0이면 비율도 0이다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Health|Regenerative Armor")
    float MaxRegenerativeArmor = 0.0f;

    // --- 현재 / 최대 재생 쉴드의 0~1 비율. 게이지 머티리얼의 Percent에 전달한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Health|Regenerative Armor")
    float RegenerativeArmorPercent = 0.0f;

    // --- 현재 사용 가능한 대쉬 개수. 실제 소모/충전 메시지를 수신한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Dash")
    int32 DashCharges = 0;

    // --- GAS 보너스를 포함한 최대 횟수. 게이지 SegmentCount에 전달한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Dash")
    int32 MaxDashCharges = 0;

    // --- 현재 / 최대 대쉬 횟수(0~1). 머테리얼 Percent에 전달한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Dash")
    float DashPercent = 0.0f;

    // --- 실제 어빌리티 시전 가능 상태. BP가 불가 시 채도를 50% 낮춰 표시한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Player Dash")
    bool bCanDash = false;

    // --- 기존 HUD의 현재 체력 / 최대 체력 표시용 텍스트.
    UFUNCTION(BlueprintPure, FieldNotify, Category="Player Health")
    FText GetHPText() const;

protected:
    virtual void BeginDestroy() override;

private:
    void SetHealth(float NewHP, float NewMaxHP);
    void SetRegenerativeArmor(float NewArmor, float NewMaxArmor);
    void HandleHealthChanged(FGameplayTag Channel, const FTerPlayerUIHealthMessage& Message);
    void HandleDashChanged(FGameplayTag Channel, const FTerPlayerUIDashMessage& Message);
    void SetDashCharges(int32 Charges, int32 Maximum);

    TWeakObjectPtr<APlayerController> OwnerController;
    FGameplayMessageListenerHandle HealthListener;
    FGameplayMessageListenerHandle DashListener;
};
