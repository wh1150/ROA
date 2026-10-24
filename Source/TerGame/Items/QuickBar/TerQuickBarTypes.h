#pragma once

#include "CoreMinimal.h"
#include "TerQuickBarTypes.generated.h"

class UTerItemDefinition;
class UTerItemInstance;
class ATerPlayerState;
class APlayerController;

USTRUCT(BlueprintType)
struct TERGAME_API FTerQuickBarChangedMessage
{
	GENERATED_BODY()

	// --- 메시지를 수신할 HUD의 소유 플레이어를 구분한다.
	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	TObjectPtr<ATerPlayerState> PlayerState = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	TObjectPtr<UTerItemDefinition> Definition;

	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	TObjectPtr<UTerItemInstance> ItemInstance;

	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	int32 Quantity = 0;

	// --- 남은 사용 횟수. 충전형은 CurrentCharges, 일반 소모품은 전체 스택 개수다.
	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	int32 RemainingUses = 0;

	UPROPERTY(BlueprintReadOnly, Category="QuickBar|Message")
	bool bIsActive = false;
};

// --- HUD가 늦게 생성되어도 기존 슬롯 상태를 메시지로 요청한다. 슬롯은 0부터 시작한다.
USTRUCT()
struct TERGAME_API FTerQuickBarStateRequest
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<APlayerController> PlayerController = nullptr;

	UPROPERTY()
	int32 SlotIndex = INDEX_NONE;
};
