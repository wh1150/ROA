#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerInventoryBlueprintLibrary.generated.h"

class APlayerController;
class UTerItemDefinition;
class UTerInventorySocketConfiguration;

// --- 인벤토리 데이터만 제공한다. 위젯 생성·배치·디자인은 BP에서 처리한다.
UCLASS()
class TERGAME_API UTerInventoryBlueprintLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    // --- 개발용 최소 수량을 보충한다. 재호출해도 기존 수량만큼 중복 지급하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Testing", meta=(DevelopmentOnly))
    static int32 GrantInventoryTestItems(APlayerController* Player,
        const TArray<UTerItemDefinition*>& Definitions, int32 QuantityPerDefinition = 1);

    // --- ListView의 Set List Items에 전달할 실제 ItemInstance 목록을 반환한다.
    UFUNCTION(BlueprintPure, Category="Inventory|Items")
    static TArray<UObject*> GetInventoryListItems(APlayerController* Player);

    // --- 설정에서 목록 데이터만 만든다. TEST 연결은 보유 인스턴스를 참조하며 장착하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Sockets", meta=(DefaultToSelf="Owner"))
    static TArray<UObject*> CreateSocketCollectionItems(UObject* Owner,
        const UTerInventorySocketConfiguration* Configuration,
        const TArray<UObject*>& InventoryItems, bool bConnectTESTItems = false);
};
