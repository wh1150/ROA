#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "MVVMViewModelBase.h"
#include "TerQuickBarViewModel.generated.h"

class APlayerController;
class ATerPlayerState;
struct FTerQuickBarChangedMessage;

// --- 퀵슬롯의 실제 남은 사용 횟수를 메시지로 받아 HUD에 제공한다.
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerQuickBarViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    // --- HUD Construct에서 호출한다. SlotIndex는 0부터 시작하며 BP가 표시할 슬롯을 선택한다.
    UFUNCTION(BlueprintCallable, Category="Quick Bar")
    bool StartListening(APlayerController* PlayerController, int32 SlotIndex = 0);

    // --- HUD Destruct에서 구독을 해제하고 표시 수량을 0으로 돌린다.
    UFUNCTION(BlueprintCallable, Category="Quick Bar")
    void StopListening();

    // --- 포션은 남은 충전 횟수, 일반 소모품은 스택 개수. 엔트리 개수에 View Binding한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Quick Bar")
    int32 RemainingUses = 0;

protected:
    virtual void BeginDestroy() override;

private:
    void HandleSlotChanged(FGameplayTag Channel, const FTerQuickBarChangedMessage& Message);

    TWeakObjectPtr<APlayerController> OwnerController;
    TWeakObjectPtr<ATerPlayerState> SourcePlayerState;
    FGameplayMessageListenerHandle SlotListener;
    int32 WatchedSlotIndex = INDEX_NONE;
};
