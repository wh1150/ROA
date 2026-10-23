#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/FrontEnd/TerInventoryModuleLinkWidget.h"
#include "UI/FrontEnd/TerInventoryModuleSocketItem.h"
#include "TerInventoryPlayerWidget.generated.h"

class UTerInventoryScreen;
class UCameraComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UTerInventorySocketCollectionItem;
class UListView;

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

    // --- 메뉴 진입 시 선택할 모듈 페이즈. 화면 구성과 가시성은 BP 이벤트에서 결정한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Phase")
    ETerInventoryModulePhase InitialModulePhase = ETerInventoryModulePhase::None;

    // --- 선택 상태의 단일 기준. 대상 옆 아이콘과 하단 아이콘이 같은 함수를 호출한다.
    UPROPERTY(BlueprintReadOnly, Category="Inventory|Module Phase")
    ETerInventoryModulePhase CurrentModulePhase = ETerInventoryModulePhase::None;

    // --- 메뉴 재진입 초기화. 같은 위젯을 재사용해도 BP 표시 상태를 한 번 동기화한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Phase")
    void InitializeModulePhases();

    // --- 중복 선택은 무시한다. 실제 모듈 장착이나 게임플레이 객체 변경은 수행하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Phase")
    void SelectModulePhase(ETerInventoryModulePhase Phase);

    // --- 하단 탐색 전용. 최초 진입은 기존 도킹, 모듈 간 전환은 BP Close 완료를 기다린다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Phase")
    void NavigateModulePhase(ETerInventoryModulePhase Phase);

    // --- BP 소켓 목록 Close 완료에서 호출한다. 모듈 전환 또는 전신샷 복귀 이동을 이어간다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Phase")
    void CompleteModulePhaseSwitch();

    // --- 모듈 전환 시 퇴장/등장 블링크 각각의 시간(초). Close가 더 길면 완료까지 기다린다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Switch|Animation",
        meta=(ClampMin="0", Units="s"))
    float ModuleSwitchBlinkDuration = 0.3f;

    // --- 모듈 전환 퇴장/등장의 블링크 횟수. 최초 도킹 블링크와 독립적이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Switch|Animation", meta=(ClampMin="1"))
    int32 ModuleSwitchBlinkCount = 3;

    // --- 좌우 버튼용 순환 선택. 양수는 다음, 음수는 이전 페이즈이며 0은 무시한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Phase")
    void CycleModulePhase(int32 Direction);

    // --- Widget Switcher, 제목, 아이콘 선택 표시 등 디자인 연결은 호스트 BP가 소유한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Module Phase")
    void OnModulePhaseChanged(ETerInventoryModulePhase Phase);

    // --- 선택 아이콘의 블링크 시간(초). 이동은 블링크 완료 후 시작한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Dock|Animation",
        meta=(ClampMin="0", Units="s"))
    float DockBlinkDuration = 0.24f;

    // --- 선택 확인 블링크 횟수. 마지막에는 켜진 상태로 이동한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Dock|Animation", meta=(ClampMin="1"))
    int32 DockBlinkCount = 3;

    // --- 오버레이 원점으로 이동하는 시간(초). 0이면 블링크 후 즉시 도착한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Dock|Animation",
        meta=(ClampMin="0", Units="s"))
    float DockMoveDuration = 0.35f;

    // --- 원래 위치로 복귀하는 시간(초). 취소 시 현재 표시 진행도에서 이어서 복귀한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Dock|Animation",
        meta=(ClampMin="0", Units="s"))
    float DockReturnDuration = 0.25f;

    // --- 정규화 시간 0~1 → 이동 진행도. None은 선형이며 도착/복귀 끝점은 고정한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Dock|Animation")
    TObjectPtr<UCurveFloat> DockMoveCurve;

    // --- 도착 시 원래 아이콘 크기에 곱할 배율. 기본 1.2배이며 실제 적용은 BP가 수행한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Dock|Appearance", meta=(ClampMin="0.01"))
    float DockedIconScale = 1.2f;

    // --- 엘리 소켓 표시 목록. 순서와 아이콘·추가 모듈칸 수는 이 BP 배열에서 설정한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Sockets")
    TArray<FTerInventoryModuleSocketDefinition> CharacterModuleSockets;

    // --- 무기 소켓 표시 목록. 초기 BP 설정은 I~IV, 추가 모듈칸 1개씩이다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Sockets")
    TArray<FTerInventoryModuleSocketDefinition> WeaponModuleSockets;

    // --- 스겟도 동일 구조를 사용한다. 초기 BP 설정은 네 소켓, 추가 모듈칸 수 0이다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Sockets")
    TArray<FTerInventoryModuleSocketDefinition> SugetModuleSockets;

    UFUNCTION(BlueprintPure, Category="Inventory|Module Dock")
    FTerInventoryModuleDockFrame GetModuleLinkDockFrame(ETerInventoryModulePhase Phase) const;

    UFUNCTION(BlueprintPure, Category="Inventory|Module Sockets")
    bool ShouldShowModuleSockets() const;

    // --- 현재 페이즈의 표시 데이터를 반환한다. 장착 시스템이나 위젯을 생성하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Sockets")
    TArray<UObject*> GetModuleSocketItems();

    // --- 목록의 단일 선택을 기록한다. 실제 모듈 장착 동작은 후속 데이터 연결에서 처리한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Sockets")
    void SelectModuleSocket(UObject* Item);

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Module Sockets")
    int32 SelectedModuleSocketIndex = INDEX_NONE;

    // --- 표시 중인 소켓 엔트리의 Close를 재생한다. 가장 늦은 엔트리 종료 후 완료 이벤트를 한 번 호출한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Sockets")
    void PlayModuleSocketClose(UListView* SocketList);

    // --- 소켓 목록 Close 종료. 목록 숨김과 CompleteModulePhaseSwitch 호출은 BP가 결정한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Module Sockets")
    void OnModuleSocketCloseFinished();

    // --- BP에서 링크 Transform·가시성과 소켓 목록 표시를 갱신한다. 완료 후 반복 호출하지 않는다.
    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Module Dock")
    void OnModuleDockUpdated();

    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Module Sockets")
    void OnModuleSocketSelected(int32 SocketIndex);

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
    bool bModulePhaseInitialized = false;

    enum class EModuleDockStage : uint8
    {
        Overview,
        Blinking,
        Moving,
        Focused,
        ReturnClosing,
        Returning,
        Switching,
        SwitchEntering
    };
    EModuleDockStage ModuleDockStage = EModuleDockStage::Overview;
    ETerInventoryModulePhase DockPhase = ETerInventoryModulePhase::None;
    ETerInventoryModulePhase PendingDockPhase = ETerInventoryModulePhase::None;
    float DockElapsed = 0.0f;
    float DockProgress = 0.0f;
    float DockReturnStart = 0.0f;
    float DockOpacity = 1.0f;
    bool bModuleSwitchCloseFinished = false;
    void BeginModuleReturn(ETerInventoryModulePhase NextPhase);
    void UpdateModuleDock(float DeltaTime);
    void UpdateModuleSwitch();
    void UpdateModuleDockMovement();
    void SetDockOpacity(float Opacity);
    static float EvaluateBlinkOpacity(float Progress, int32 Count, bool bEntering);

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTerInventoryModuleSocketItem>> ModuleSocketItems;

    // 음수면 대기 없음. 재호출 시 마지막 Close 기준으로 갱신한다.
    float ModuleSocketCloseRemaining = -1.0f;
    void UpdateModuleSocketClose(float DeltaTime);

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
