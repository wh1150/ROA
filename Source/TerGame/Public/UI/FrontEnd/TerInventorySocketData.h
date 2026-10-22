#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerInventorySocketData.generated.h"

class UTerItemDefinition;
class UTerItemInstance;

// --- 화면 상태의 값만 정의한다. 전환과 가시성은 인벤토리 BP가 관리한다.
UENUM(BlueprintType)
enum class ETerInventoryPresentation : uint8
{
    Closed,
    Opening,
    Collections,
    SocketSelection
};

// --- 장착 슬롯 설정. 위치는 메시 소켓으로 식별하며 UI 레이아웃은 포함하지 않는다.
USTRUCT(BlueprintType)
struct FTerInventorySocketDefinition
{
    GENERATED_BODY()

    // --- 컬렉션 내부의 고유 ID. 메시 소켓 이름이나 배열 인덱스와 구분한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket")
    FName SocketId;

    // --- 빈 슬롯에도 표시할 이름.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket")
    FText DisplayName;

    // --- 장착 위치를 가진 Skeletal Mesh Component 이름. 비우면 소켓을 가진 메시를 찾는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket|Mesh")
    FName MeshComponentName;

    // --- 장착 위치와 향후 카메라 포커스에 사용할 메시 소켓 또는 본 이름.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket|Mesh")
    FName MeshSocketName;

    // --- 소켓 선택 시 기존 UICamera 요청에 전달할 프로필 태그. 비우면 전신 프로필을 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket|Camera")
    FGameplayTag CameraProfileTag;

    // --- TEST 전용 연결. 테스트 모드에서 보유 중인 같은 정의의 인스턴스를 표시용으로 참조한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Socket|TEST")
    TObjectPtr<UTerItemDefinition> TESTItemDefinition;
};

// --- 하나의 소켓 목록. 배열 순서가 컬렉션 탐색 순서다.
USTRUCT(BlueprintType)
struct FTerInventorySocketCollectionDefinition
{
    GENERATED_BODY()

    // --- 컬렉션 고유 ID. 저장/참조 시 배열 인덱스 대신 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Collection")
    FName CollectionId;

    // --- 컬렉션 헤더에 표시할 이름.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Collection")
    FText DisplayName;

    // --- P3 컬렉션 리드라인의 대표 메시 컴포넌트. 내부 소켓의 장착 위치와 별개다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Collection|Leader")
    FName LeaderMeshComponentName;

    // --- P3 컬렉션 리드라인이 출발할 대표 메시 소켓 또는 본 이름.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Collection|Leader")
    FName LeaderSocketName;

    // --- 이 컬렉션의 소켓들. 목록 순서가 내부 탐색 순서다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Collection",
        meta=(TitleProperty="SocketId"))
    TArray<FTerInventorySocketDefinition> Sockets;
};

// --- BP 목록에 공급할 컬렉션 설정 에셋. 위젯 클래스와 배치 설정은 WBP에서 관리한다.
UCLASS(BlueprintType)
class TERGAME_API UTerInventorySocketConfiguration : public UDataAsset
{
    GENERATED_BODY()

public:
    // --- 고유 ID를 가진 컬렉션 목록. 중복/None ID는 런타임 목록 생성 시 제외한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory",
        meta=(TitleProperty="CollectionId"))
    TArray<FTerInventorySocketCollectionDefinition> Collections;
};

// --- ListView용 런타임 소켓 데이터. 선택과 위젯 수명은 관리하지 않는다.
UCLASS(BlueprintType)
class TERGAME_API UTerInventorySocketItem : public UObject
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadOnly, Category="Inventory|Socket")
    FName CollectionId;

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Socket")
    int32 CollectionIndex = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Socket")
    int32 SocketIndex = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Socket")
    FTerInventorySocketDefinition Definition;

    // --- 실제 장착 시스템에서 갱신할 참조. TEST 연결은 표시용이며 실제 장착을 수행하지 않는다.
    UPROPERTY(BlueprintReadWrite, Category="Inventory|Socket")
    TObjectPtr<UTerItemInstance> EquippedItem;

    // --- 슬롯 이름과 장착 아이템 이름을 반환한다. 빈 슬롯은 EMPTY로 표시한다.
    UFUNCTION(BlueprintPure, Category="Inventory|Socket")
    FText GetDisplayText() const;
};

// --- ListView용 런타임 컬렉션 데이터. 하위 목록에도 UObject 배열을 그대로 전달한다.
UCLASS(BlueprintType)
class TERGAME_API UTerInventorySocketCollectionItem : public UObject
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadOnly, Category="Inventory|Collection")
    FName CollectionId;

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Collection")
    FText DisplayName;

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Collection")
    int32 CollectionIndex = INDEX_NONE;

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Collection")
    FName LeaderMeshComponentName;

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Collection")
    FName LeaderSocketName;

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Collection")
    TArray<TObjectPtr<UObject>> Sockets;
};
