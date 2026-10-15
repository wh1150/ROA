#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TerInventoryPlayerWidget.generated.h"

class UTerInventoryScreen;
class UCameraComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UTerInventorySocketCollectionItem;

// --- BP가 배치한 연결 지점만 참조한다. 위젯 생성이나 배치를 소유하지 않는다.
struct FTerInventoryCollectionLeader
{
    TWeakObjectPtr<UTerInventorySocketCollectionItem> Collection;
    TWeakObjectPtr<UWidget> ConnectionWidget;
};

struct FTerInventoryOutlineMeshState
{
    TWeakObjectPtr<USkeletalMeshComponent> Mesh;
    bool bPreviousCustomDepth = false;
    int32 PreviousStencil = 0;
};

// --- 플레이어 인벤토리의 실루엣·소켓 리드라인. 스겟 패널과 독립적으로 표시한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryPlayerWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UTerInventoryPlayerWidget(const FObjectInitializer& ObjectInitializer);

    // --- 인벤토리가 열린 동안 플레이어 실루엣과 소켓 리드라인을 표시한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Body")
    bool bShowBodyLeaders = true;

    // --- BP 위젯 왼쪽 상단으로 연결한다. 재등록은 데이터를 교체하며 Collection=null이면 해제한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Body|Leaders")
    void RegisterCollectionLeader(UTerInventorySocketCollectionItem* Collection,
        UWidget* ConnectionWidget);

    // --- 메뉴 초기화 시 이전 연결 참조를 비운다. 위젯 자체는 변경하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Body|Leaders")
    void ClearCollectionLeaders();

    // --- 선 불투명도(0~1). 화면 모드와 블링크 연출은 스크린 BP에서 제어한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Body|Leaders",
        meta=(ClampMin="0.0", ClampMax="1.0"))
    float CollectionLeaderOpacity = 1.0f;

    // --- 실루엣 아웃라인의 색과 불투명도.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Body|Outline")
    FLinearColor OutlineColor = FLinearColor(0.25f, 0.8f, 1.0f, 1.0f);

    // --- 화면 픽셀 기준 아웃라인 두께. 0이면 아웃라인만 숨긴다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Body|Outline",
        meta=(ClampMin="0.0"))
    float OutlineThickness = 1.5f;

    // --- 리드라인의 색과 불투명도.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Body|Leaders")
    FLinearColor LeaderColor = FLinearColor(0.25f, 0.8f, 1.0f, 1.0f);

    // --- 화면 픽셀 기준 리드라인 두께.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Body|Leaders",
        meta=(ClampMin="0.0"))
    float LeaderThickness = 1.5f;

    // --- 몸체 내부의 선을 가리는 포스트프로세스 머티리얼. 기본 에셋의 파라미터를 유지한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Body|Material")
    TObjectPtr<UMaterialInterface> BodyLeaderMaterial;

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

private:
    void HandleMenuActivated();
    void HandleVisibilityChanged(ESlateVisibility NewVisibility);
    void BeginBodyLeaders();
    void EndBodyLeaders();
    void UpdateBodyLeaders();
    USkeletalMeshComponent* ResolveSocketMesh(const UTerInventorySocketCollectionItem& Collection,
        TConstArrayView<USkeletalMeshComponent*> Meshes) const;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> BodyLeaderMID;

    TArray<FTerInventoryCollectionLeader> CollectionLeaders;

    // --- 셰이더의 고정 슬롯 이름은 생성 시 캐시하고 Tick에서는 재사용한다.
    static constexpr int32 MaxBodyLeaders = 16;
    FName LeaderParameterNames[MaxBodyLeaders];
    FName ElbowParameterNames[MaxBodyLeaders];

    TWeakObjectPtr<UTerInventoryScreen> MenuOwner;
    TWeakObjectPtr<UCameraComponent> BodyLeaderCamera;
    TWeakObjectPtr<APawn> BodyLeaderPawn;
    TArray<FTerInventoryOutlineMeshState> OutlineMeshes;
    float PreviousPostProcessWeight = 0.0f;
    int32 BodyStencil = 0;
};
