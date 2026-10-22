#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "Styling/SlateBrush.h"
#include "TerInventoryModuleSocketItem.generated.h"

// --- BP가 작성하는 표시용 소켓. 실제 장착 데이터와 구분하며 위젯 배치는 포함하지 않는다.
USTRUCT(BlueprintType)
struct FTerInventoryModuleSocketDefinition
{
    GENERATED_BODY()

    // --- 소켓 이름/로마 숫자. 아이콘을 쓰는 소켓에서는 툴팁과 접근성 이름으로도 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket")
    FText Label;

    // --- 소켓 표시 아이콘. 비어 있으면 BP에서 Label을 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket")
    FSlateBrush Icon;

    // --- 오른쪽 추가 모듈칸 수. 0이면 빈 목록이며 이후 양수로 늘릴 수 있다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket", meta=(ClampMin="0"))
    int32 AdditionalModuleSlots = 1;
};

// --- 추가 모듈칸 ListView의 항목 식별자. 추상 UObject 대신 생성 가능한 표시 데이터를 사용한다.
UCLASS()
class TERGAME_API UTerInventoryAdditionalModuleSlotItem : public UObject
{
    GENERATED_BODY()
};

// --- ListView에 공급하는 소켓 표시 데이터. 실제 아이템 장착을 수행하지 않는다.
UCLASS(BlueprintType)
class TERGAME_API UTerInventoryModuleSocketItem : public UObject
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadOnly, Category="Socket")
    FTerInventoryModuleSocketDefinition Definition;

    UPROPERTY(BlueprintReadOnly, Category="Socket")
    int32 SocketIndex = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly, Category="Socket")
    TArray<TObjectPtr<UObject>> AdditionalSlots;
};

// --- 목록 데이터와 선택만 BP에 전달한다. 이미지·텍스트·추가칸·선택 표시는 BP가 구성한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryModuleSocketEntryWidget : public UUserWidget, public IUserObjectListEntry
{
    GENERATED_BODY()

protected:
    virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;
    virtual void NativeOnItemSelectionChanged(bool bIsSelected) override;

    UFUNCTION(BlueprintImplementableEvent, Category="Socket")
    void PresentSocketItem(UTerInventoryModuleSocketItem* Item);

    UFUNCTION(BlueprintImplementableEvent, Category="Socket")
    void PresentSocketSelection(bool bIsSelected);
};
