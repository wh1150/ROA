#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "FieldNotificationId.h"
#include "Types/SlateEnums.h"
#include "UI/FrontEnd/TerInventoryModuleLinkWidget.h"
#include "UI/FrontEnd/TerInventoryModuleSocketItem.h"
#include "UI/FrontEnd/TerInventoryModuleSocketListWidget.h"
#include "UI/Foundation/TerUITextRevealExtension.h"
#include "UI/Foundation/TerWidgetOpacityTrack.h"
#include "TerInventoryPlayerWidget.generated.h"

class UTerInventoryScreen;
class UCameraComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USkeletalMeshComponent;
class UListView;
class UButton;
class UImage;
class UTerEquipmentViewModel;
class UTerInventorySocketWidget;
class UTerItemEntryViewModel;
class UTerKeyHintWidget;
class UTerElectronicGaugeWidget;

struct FTerInventoryOutlineMeshState
{
    TWeakObjectPtr<USkeletalMeshComponent> Mesh;
    bool bPreviousCustomDepth = false;
    int32 PreviousStencil = 0;
};

// --- 인벤토리 모듈 탐색·장비 정보와 플레이어 실루엣을 관리한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryPlayerWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    UTerInventoryPlayerWidget(const FObjectInitializer& ObjectInitializer);
    // --- 진입 효과 완료 후 BP가 지정한 제목 텍스트만 재생한다. 조작 기호는 목록에 넣지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Text Reveal")
    void ReplayInventoryText();

    // --- 진입 또는 모듈 전환이 완료되면 아이템 목록을 순서대로 표시한다.
    void RequestInventoryItemsEntrance();

    // --- 복호화 대상 TextBlock 이름. BP 위젯 계층과 배치는 변경하지 않는다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Text Reveal")
    TArray<FName> RevealTextNames;

    // --- 제목 복호화 시간·점멸·미복원 불투명도. 메뉴의 위젯 시계를 따른다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Text Reveal")
    FTerUITextRevealSettings TextReveal;

    // --- 장착 상태의 정보 카드 배경 색이다. 강조색은 공통 엔트리의 스타일을 사용한다.
    UPROPERTY(EditDefaultsOnly, Category="Inventory|Module Info|Colors")
    FLinearColor EquippedCardBackground = FLinearColor(0.003f, 0.016f, 0.065f, 1.0f);

    // --- 선택 카드에 표시한 아이템이 미장착일 때의 배경 색이다.
    UPROPERTY(EditDefaultsOnly, Category="Inventory|Module Info|Colors")
    FLinearColor SelectedCardBackground = FLinearColor(0.003f, 0.036f, 0.011f, 1.0f);


    // --- 인벤토리 효과가 기존 몸체 스텐실을 공유한다. 0이면 아직 몸체 마스크가 없다.
    int32 GetBodyStencil() const { return BodyStencil; }

    // --- 메뉴 자동 포커스는 현재 입력 단계의 링크·소켓 목록·인벤 목록으로만 전달한다.
    UWidget* GetNavigationFocusTarget() const;

    // --- 목록에 포커스가 있을 때 확인 키로 선택 또는 장착한다.
    bool HandleInventoryItemConfirm(bool bIsRepeat);

    // --- 방향키로 상세 소켓과 오른쪽 아이템 목록을 이동한다.
    bool MoveSocketSelection(int32 Direction);
    bool MoveInventorySelection(int32 Direction);
    bool MoveOverviewModuleSelection(int32 Direction);

    // --- 열림/재진입 시 실제 탐색 대상이 Slate에 준비되면 한 번 포커스를 잡는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Navigation")
    void RequestNavigationFocus();

    // --- 메뉴 진입 시 선택할 모듈 페이즈. 화면 구성과 가시성은 BP 이벤트에서 결정한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Phase")
    ETerInventoryModulePhase InitialModulePhase = ETerInventoryModulePhase::None;

    // --- 선택 상태의 단일 기준. 대상 옆 아이콘과 하단 아이콘이 같은 함수를 호출한다.
    UPROPERTY(BlueprintReadOnly, Category="Inventory|Module Phase")
    ETerInventoryModulePhase CurrentModulePhase = ETerInventoryModulePhase::None;

    // --- 메뉴 재진입 초기화. 같은 위젯을 재사용해도 BP 표시 상태를 한 번 동기화한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Phase")
    void InitializeModulePhases();

    void ApplyInventoryEntrySlot(FGameplayTag EntrySlot);

    // --- 최초 진입은 생성 연출, bBlinkOnly가 true인 전신샷 복귀는 완성된 링크를 함께 블링크한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Phase")
    void ReplayModuleLinks(bool bBlinkOnly = false);

    // --- 중복 선택은 무시한다. 실제 모듈 장착이나 게임플레이 객체 변경은 수행하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Phase")
    void SelectModulePhase(ETerInventoryModulePhase Phase);

    // --- 하단 탐색 전용. 위치 이동 없이 목록 퇴장 후 해칭 아이콘을 블링크 교체한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Phase")
    void NavigateModulePhase(ETerInventoryModulePhase Phase);

    // --- BP 소켓 목록 Close 완료에서 호출한다. 모듈 전환 또는 전신샷 복귀 이동을 이어간다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Phase")
    void CompleteModulePhaseSwitch();

    // --- 목록 Close 완료 후 아이콘 퇴장/등장 블링크 각각의 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Switch|Animation",
        meta=(ClampMin="0", Units="s"))
    float ModuleSwitchBlinkDuration = 0.3f;

    // --- 모듈 전환 퇴장/등장의 블링크 횟수. 최초 도킹 블링크와 독립적이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Switch|Animation", meta=(ClampMin="1"))
    int32 ModuleSwitchBlinkCount = 3;

    // --- 좌우 버튼용 순환 선택. 양수는 다음, 음수는 이전 페이즈이며 0은 무시한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Phase")
    void CycleModulePhase(int32 Direction);

    // --- 기본 선택 표시와 카메라 요청을 갱신한다. BP 확장 시 Parent 호출 후 추가 연출을 연결한다.
    UFUNCTION(BlueprintNativeEvent, Category="Inventory|Module Phase")
    void OnModulePhaseChanged(ETerInventoryModulePhase Phase);
    virtual void OnModulePhaseChanged_Implementation(ETerInventoryModulePhase Phase);

    // --- 모듈 선택 시 요청할 카메라 태그. 시퀀스와 구도는 카메라 프로필 에셋에서 관리한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Camera",
        meta=(Categories="Ter.Camera.Profile"))
    FGameplayTag OverviewCameraProfile;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Camera",
        meta=(Categories="Ter.Camera.Profile"))
    FGameplayTag EllyCameraProfile;

    // --- 부위 슬롯 태그별 카메라 프로필. 비어 있는 부위는 Elly Camera Profile을 사용한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Camera",
        meta=(ToolTip="키는 장비 슬롯 태그, 값은 카메라 프로필 태그입니다. Head는 기본 엘리 구도를 사용하며 Torso/Arm/Leg 기본 연결은 BP에서 변경할 수 있습니다."))
    TMap<FGameplayTag, FGameplayTag> SocketCameraProfiles;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Camera",
        meta=(Categories="Ter.Camera.Profile"))
    FGameplayTag WeaponCameraProfile;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Camera",
        meta=(Categories="Ter.Camera.Profile"))
    FGameplayTag SugetCameraProfile;

    // --- 선택 인디케이터 이동 보간 속도. 0이면 즉시 이동하며 높을수록 빠르게 수렴한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Socket Selection",
        meta=(ClampMin="0"))
    float SelectionIndicatorInterpSpeed = 14.0f;

    // --- 커브의 입력과 출력은 이동 진행도 0~1이다. 비워 두면 기존 소켓 보간을 사용한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Socket Selection")
    TObjectPtr<UCurveFloat> SocketSelectionMoveCurve;

    // --- 커브를 지정했을 때 소켓 바가 이동하는 시간이다. 0초는 즉시 이동한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Socket Selection", meta=(ClampMin="0", Units="s"))
    float SocketSelectionMoveDuration = 0.18f;

    // --- 목록 바의 이동 진행도를 0~1 커브로 편집한다. 비우면 소켓 커브 또는 Cubic Out을 사용한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item Selection")
    TObjectPtr<UCurveFloat> InventorySelectionMoveCurve;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Item Selection", meta=(ClampMin="0", Units="s"))
    float InventorySelectionMoveDuration = 0.18f;

    // --- 한 칸에 해당하는 전력. 최대 전력에 맞춰 1~100칸으로 표시한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Power", meta=(ClampMin="0.01", ToolTip="한 칸당 전력. 기본값 10. 표시 칸 수는 최대 100개입니다."))
    float PowerPerSegment = 10.0f;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Power", meta=(ClampMin="0",Units="s"))
    float PowerFillDuration = 0.35f;

    // --- 정규화 시간 0~1에서 전력 표시 진행도를 계산한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Power")
    TObjectPtr<UCurveFloat> PowerFillCurve;

    // --- 선택한 모듈 칸의 시각 영역 기준 정렬점. (0,0)은 좌상단, (0.5,1)은 하단 중앙이다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Socket Selection")
    FVector2D SelectionAnchorAlignment = FVector2D(0.0f, 0.5f);

    // --- 인디케이터 시각 영역에서 맞출 점. (0.5,0)은 위쪽 중앙이며 회전된 BP도 지원한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Socket Selection")
    FVector2D SelectionIndicatorAlignment = FVector2D(0.0f, 0.5f);

    // --- 정렬점 적용 후 위치 보정(Slate 단위). X+ 오른쪽, Y+ 아래쪽.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Socket Selection")
    FVector2D SelectionIndicatorOffset = FVector2D::ZeroVector;

    // --- 선택 아이콘의 블링크 시간(초). 이동은 블링크 완료 후 시작한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Dock|Animation",
        meta=(ClampMin="0", Units="s"))
    float DockBlinkDuration = 0.24f;

    // --- 선택 확인 블링크 횟수. 마지막에는 켜진 상태로 이동한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Module Dock|Animation", meta=(ClampMin="1"))
    int32 DockBlinkCount = 3;

    // --- Preview 자리에서 OverviewTarget으로 이동하는 시간(초). 0이면 블링크 후 즉시 도착한다.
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

    // --- 엘리 소켓 표시 목록. 순서와 아이콘·추가 모듈칸 수는 이 BP 배열에서 설정한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Sockets")
    TArray<FTerInventoryModuleSocketDefinition> CharacterModuleSockets;

    // --- 버스트 소켓 외형. 기존 BP에 저장된 값을 유지하도록 속성 이름을 보존한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Sockets", meta=(DisplayName="Burst Module Socket Appearance"))
    TArray<FTerInventoryModuleSocketDefinition> WeaponModuleSockets;

    // --- 스겟도 동일 구조를 사용한다. 초기 BP 설정은 네 소켓, 추가 모듈칸 수 0이다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Sockets")
    TArray<FTerInventoryModuleSocketDefinition> SugetModuleSockets;

    // --- 외형 화면 스켈레탈 탭 소켓(머리, 헤어, 몸통, 팔, 다리, 의상 순). 라벨은 장비 칸 이름을 쓰고 아이콘만 여기서 정한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Sockets")
    TArray<FTerInventoryModuleSocketDefinition> AppearanceSkeletalSockets;

    // --- 외형 화면 스태틱 탭 소켓(머리 장식, 견갑, 등, 척추, 꼬리뼈, 팔꿈치, 손, 무릎, 발 순).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Sockets")
    TArray<FTerInventoryModuleSocketDefinition> AppearanceStaticSockets;

    // --- 이 화면이 보여 줄 아이템 분류(2026-11-25). 비우면 모든 분류. 외형 화면은 Ter.Item.Category.Cosmetic.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Equipment", meta=(Categories="Ter.Item.Category"))
    FGameplayTagContainer RequiredItemCategories;

    // --- 부위 선택 중 이미 장착한 아이템을 다시 확인(또는 같은 항목 두 번 클릭)하면 해제한다(2026-11-25 외형 화면).
    // 확인 키 안내가 "해제"로 바뀐다. 교체 전용 칸(외형 머리/몸통/팔/다리)은 해제하지 않는다. 기존 인벤토리는 false(교체만).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Equipment")
    bool bConfirmUnequipsEquippedItem = false;

    // --- 이 화면에서 뺄 아이템 분류. 기본값은 외형(Cosmetic): 기존 인벤토리는 외형 아이템을 보이지 않는다. 외형 화면은 비운다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Equipment", meta=(Categories="Ter.Item.Category"))
    FGameplayTagContainer ExcludedItemCategories;

    UFUNCTION(BlueprintPure, Category="Inventory|Module Dock")
    FTerInventoryModuleDockFrame GetModuleLinkDockFrame(ETerInventoryModulePhase Phase) const;

    UFUNCTION(BlueprintPure, Category="Inventory|Module Sockets")
    bool ShouldShowModuleSockets() const;

    // --- 현재 페이즈의 표시 데이터를 반환한다. 장착 시스템이나 위젯을 생성하지 않는다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Sockets")
    TArray<UObject*> GetModuleSocketItems();

    // --- 캐릭터 부위를 선택하면 기존 장비 ViewModel의 호환 후보로 인벤토리를 필터링한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Sockets")
    void SelectModuleSocket(UObject* Item);

    // --- 선택한 캐릭터 부위에 보유 아이템을 장착한다. 실제 검증·장착은 장비 ViewModel에 맡긴다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Equipment")
    bool EquipSelectedInventoryItem(UObject* Item);

    // --- BP가 생성한 ViewModel을 입력 처리에 공유한다. 표시 연결은 BP View Binding이 소유한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Equipment")
    void SetEquipmentViewModel(UTerEquipmentViewModel* NewViewModel);


    UPROPERTY(BlueprintReadOnly, Category="Inventory|Module Sockets")
    int32 SelectedModuleSocketIndex = INDEX_NONE;

    // --- 표시 중인 소켓 엔트리의 Close를 재생한다. 가장 늦은 엔트리 종료 후 완료 이벤트를 한 번 호출한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Sockets")
    void PlayModuleSocketClose(UListView* SocketList);

    // --- 소켓 목록 Close 종료. 기본 구현은 목록을 숨기고 대기 중인 전환/복귀를 이어간다.
    UFUNCTION(BlueprintNativeEvent, Category="Inventory|Module Sockets")
    void OnModuleSocketCloseFinished();
    virtual void OnModuleSocketCloseFinished_Implementation();

    // --- 기존 BP 배치를 기준으로 도킹 출력과 목록 상태를 적용한다. BP 확장 시 Parent를 호출한다.
    UFUNCTION(BlueprintNativeEvent, Category="Inventory|Module Dock")
    void OnModuleDockUpdated();
    virtual void OnModuleDockUpdated_Implementation();

    UFUNCTION(BlueprintNativeEvent, Category="Inventory|Module Sockets")
    void OnModuleSocketSelected(int32 SocketIndex);
    virtual void OnModuleSocketSelected_Implementation(int32 SocketIndex);

    // --- 인벤토리가 열린 동안 플레이어 실루엣 아웃라인을 표시한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Body", meta=(DisplayName="Show Body Outline"))
    bool bShowBodyLeaders = true;

    // --- 실루엣 아웃라인의 색과 불투명도.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Body|Outline")
    FLinearColor OutlineColor = FLinearColor(0.25f, 0.8f, 1.0f, 1.0f);

    // --- 화면 픽셀 기준 아웃라인 두께. 0이면 아웃라인만 숨긴다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category="Inventory|Body|Outline",
        meta=(ClampMin="0.0"))
    float OutlineThickness = 1.5f;

    // --- 디자이너가 지정하는 실루엣 아웃라인 머티리얼. 에셋은 WBP 기본값에서 연결한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Body|Material", meta=(DisplayName="Body Outline Material"))
    TObjectPtr<UMaterialInterface> BodyLeaderMaterial;

protected:
    // --- 링크와 슬롯 사이를 건너갈 때 미리보기를 유지한다.
    UPROPERTY(EditDefaultsOnly, Category="Inventory|Module Link", meta=(ClampMin="0.0", Units="s"))
    float ModuleHoverLeaveDelay = 0.25f;

    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UButton> CharacterPhaseButton;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UButton> WeaponPhaseButton;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UButton> BurstPhaseButton;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UButton> SugetPhaseButton;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> CharacterPhaseIcon;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> WeaponPhaseIcon;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> BurstPhaseIcon;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> SugetPhaseIcon;

    // --- 외형 화면의 두 탭(스켈레탈/스태틱). 기존 탭 버튼과 같은 위젯 스타일을 쓴다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UButton> SkeletalPhaseButton;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UButton> StaticPhaseButton;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> SkeletalPhaseIcon;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UImage> StaticPhaseIcon;

    // --- 소켓 선택 표시. 부모 위치와 무관하게 선택한 엔트리를 따라간다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UWidget> SocketSelectionIndicator;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UImage> InventorySelectionIndicator;

    // --- 현재 도킹된 모듈 그룹의 목록. 호버 목록과 같은 위젯이며 연결된 Overview 목록 자리로 이동한다.
    UPROPERTY(Transient, BlueprintReadOnly, Category="Inventory|Module Sockets")
    TObjectPtr<UListView> ModuleSocketList;

    // --- BP가 배치한 보유 아이템 목록. 엔트리는 기존 ItemInstance 표시를 사용한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UListView> InventoryList;

    // --- 메인 메뉴와 같은 확인/뒤로 아이콘을 사용하는 하단 안내다.
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTerKeyHintWidget> InventoryConfirmHint;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTerKeyHintWidget> InventoryBackHint;

    // --- 사용자 분리 위젯. 내부 텍스트는 장비 ViewModel의 View Binding으로 갱신한다.
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTerElectronicGaugeWidget> WBP_ElectronicGauge;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTerKeyHintWidget> InventoryPreviousModuleHint;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTerKeyHintWidget> InventoryNextModuleHint;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTerKeyHintWidget> InventoryModuleLeft;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTerKeyHintWidget> InventoryModuleRight;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTerKeyHintWidget> InventoryItemDirectionKeyHint;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTerKeyHintWidget> InventorySocketDirectionKeyHint;

    // --- 이전 BP의 외부 확인·뒤로가기 버튼을 지원한다.
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UButton> InventoryConfirmButton;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UButton> InventoryBackButton;

    // --- Designer가 배치한 현재 장착/인벤 선택 정보 패널. 레이아웃은 BP가 소유한다.
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UTerInventorySocketWidget> EquippedModuleInfo;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional))
    TObjectPtr<UTerInventorySocketWidget> SelectedModuleInfo;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Inventory|Equipment")
    TObjectPtr<UTerEquipmentViewModel> EquipmentViewModel;

    UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
    TObjectPtr<UWidgetAnimation> WGA_ModuleSocket_Open;

    // --- 최초 소켓 선택 시 선택바 등장. 키와 길이는 WBP 애니메이션에서 조정한다.
    UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
    TObjectPtr<UWidgetAnimation> WGA_SelectionBar_Appear;

    // --- 목록 닫기 시 선택바 소멸. 완료 전에는 부모 목록을 숨기지 않는다.
    UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
    TObjectPtr<UWidgetAnimation> WGA_SelectionBar_Disappear;

private:
    friend class UTerInventoryScreen;
    // --- 입력 연결과 모듈 표시 -----------------------------
    void BindModuleInputs();
    void UnbindModuleInputs();
    void BindKeyHintButtons();
    void UnbindKeyHintButtons();

    UFUNCTION()
    void HandleKeyHintConfirm();
    UFUNCTION()
    void HandleKeyHintBack();
    UFUNCTION()
    void HandleKeyHintDirection(EUINavigation Direction);
    void GatherModuleWidgets();
    int32 FindModuleListIndex(ETerInventoryModulePhase Phase) const;
    TArray<UTerInventoryModuleLinkWidget*, TInlineAllocator<8>> GetModuleLinks(
        ETerInventoryModulePhase Phase = ETerInventoryModulePhase::None) const;
    UTerInventoryModuleLinkWidget* FindWeaponLink(int32 Offset) const;
    void ApplyModuleFrame(int32 Index);
    void UpdateModuleLinkFrames(bool bOnlyDocked);
    void ApplyModuleSelection(UTerInventoryModuleLinkWidget* Link, bool bSelected);

    UFUNCTION()
    void RefreshModulePhaseIcons();
    void UpdateInventoryKeyHints(ETerInventoryModulePhase Phase);
    // --- 선택한 후보가 지금 그 칸에 장착된 아이템이고 해제할 수 있으면 true(bConfirmUnequipsEquippedItem일 때만).
    bool IsUnequipCandidate(const UTerItemEntryViewModel* Candidate) const;
    void RefreshConfirmHintLabel();
    void HandleEquipmentSelectionChanged(UObject* Source, UE::FieldNotification::FFieldId Field);
    void HandleEquipmentPowerChanged(UObject* Source, UE::FieldNotification::FFieldId Field);
    void RefreshEquipmentPowerGauge();
    void UpdateEquipmentPowerGauge(float DeltaTime);
    bool HasEquipmentPowerPreview() const;
    void ApplyEquipmentPowerDisplay(bool bPreview);
    void RefreshModuleSocketList();
    void SelectInitialModuleSocket();
    void PrepareModuleSocketLayout();
    TArray<UObject*> BuildModuleSocketItems(ETerInventoryModulePhase Phase);
    UListView* FindModulePreviewList(ETerInventoryModulePhase Phase) const;
    FGameplayTag ResolveCharacterSocketCameraProfile(FGameplayTag SlotType) const;
    void UpdateModuleHover(float DeltaTime);
    void ClearModuleHover();
    void BeginModuleHoverClose();
    void UpdateClosingModulePreviews(float DeltaTime);
    void CancelClosingModulePreview(UListView* List);
    void ResetModulePreviewList(UListView* List);
    void RefreshWeaponSelection();
    void ClearInventorySelection();
    void SelectFirstInventoryRow();
    void UpdateInventoryItemsEntrance();
    void RestoreInventoryListOpacity();

    UFUNCTION()
    void HandleModuleLinkClicked(UTerInventoryModuleLinkWidget* Link);

    UFUNCTION()
    void HandleModuleLinkHovered(UTerInventoryModuleLinkWidget* Link, bool bHovered);
    void ResetSocketSelection();
    void UpdateSelectionIndicator(float DeltaTime);
    void HandleInventoryBarSelectionChanged(UObject* Item);
    void HandleInventoryBarEntryReleased(UUserWidget& Entry);
    float GetInventorySelectionBlinkOpacity() const;
    void UpdateInventorySelectionBar(float DeltaTime);
    void ResetInventorySelectionBar();
    void HandleInventoryItemClicked(UObject* Item);
    const UTerItemEntryViewModel* FindInventoryCandidate(UObject* Item) const;
    void UpdatePendingSocketFocus();
    void FocusSocketList();

    UFUNCTION()
    void SelectCharacterModules();

    UFUNCTION()
    void SelectWeaponModules();

    UFUNCTION()
    void SelectBurstModules();

    UFUNCTION()
    void SelectSugetModules();

    UFUNCTION()
    void SelectAppearanceSkeletal();

    UFUNCTION()
    void SelectAppearanceStatic();

    UFUNCTION()
    void SelectPreviousModules();

    UFUNCTION()
    void SelectNextModules();

    // --- 모듈 전환과 소켓 연출 -----------------------------
    void BeginModuleReturn();
    void UpdateModuleDock(float DeltaTime);
    void UpdateModuleSwitch();
    void UpdateModuleDockMovement();
    void SetDockOpacity(float Opacity);
    static float EvaluateBlinkOpacity(float Progress, int32 Count, bool bEntering);
    void UpdateModuleSocketClose(float DeltaTime);
    float PlaySocketEntriesClose(UListView* List);

    // --- 위젯 수명과 몸체 아웃라인 -----------------------------
    void HandleMenuActivated();
    void HandleVisibilityChanged(ESlateVisibility NewVisibility);
    void BeginBodyOutline();
    void EndBodyOutline();
    void UpdateBodyOutline();

    // --- 목록 선택과 호버 상태 -----------------------------
    // --- 값이 있으면 목록이 다음 표시를 기다리는 중이다. 값은 복원할 불투명도다.
    TOptional<float> PendingInventoryListOpacity;
    bool bSocketFocusPending = false;
    bool bNavigationFocusPending = false;
    bool bSelectingInventoryItem = false;
    bool bSocketListOpenRequested = false;
    ETerInventoryModulePhase PreparedSocketPhase = ETerInventoryModulePhase::None;
    // --- 도킹 목록이 표시 중인 호버 항목을 그대로 이어받았는지. 이어받았으면 등장 연출을 생략한다.
    bool bSocketListContinuesPreview = false;
    FTerEquipmentSlot ActiveWeaponSlot = TerEquipmentSlots::Katana;
    bool bDockLayoutPending = false;
    ETerInventoryModulePhase HoveredModulePhase = ETerInventoryModulePhase::None;
    TWeakObjectPtr<UTerInventoryModuleLinkWidget> HoveredModuleLink;
    int32 PendingHoverSocketIndex = INDEX_NONE;
    FGameplayTag PendingInventoryEntrySlot;
    // --- Overview 대상 지오메트리가 준비되지 않았거나 화면 크기가 바뀌면 다음 Tick에 배치를 다시 계산한다.
    bool bModulePlacementPending = true;
    FVector2D ModulePlacementSize = FVector2D::ZeroVector;

    // --- 디자이너에 배치한 Preview 아이콘과 연동 대상. 인덱스가 서로 같으며 페이지 순서로 정렬한다.
    UPROPERTY(Transient)
    TArray<TObjectPtr<UTerInventoryModuleLinkWidget>> ModuleLinks;

    struct FModuleTargets
    {
        TWeakObjectPtr<UWidget> Icon;
        TWeakObjectPtr<UTerInventoryModuleSocketListWidget> List;
        TWeakObjectPtr<UWidget> ListTarget;
    };
    TArray<FModuleTargets> ModuleTargets;
    FGameplayTag PreviewSocketCameraProfile;
    float HoverCloseRemaining = -1.0f;

    // --- 이전 행의 종료 연출은 현재 호버·도킹 목록의 수명과 분리한다.
    struct FClosingModulePreview
    {
        TWeakObjectPtr<UListView> List;
        TWeakObjectPtr<UTerInventoryModuleLinkWidget> Link;
        float Remaining = 0.0f;
    };
    TArray<FClosingModulePreview, TInlineAllocator<3>> ClosingModulePreviews;
    bool bSelectionIndicatorMoving = false;
    bool bSelectionIndicatorTargetPending = false;
    bool bSelectionIndicatorPresented = false;
    FVector2D SelectionIndicatorTarget = FVector2D::ZeroVector;
    FVector2D SocketSelectionMoveStart = FVector2D::ZeroVector;
    float SocketSelectionMoveElapsed = 0.0f;
    TWeakObjectPtr<UTerInventoryModuleSocketEntryWidget> SelectedSocketEntry;

    // --- 가상화된 목록 행은 재사용되므로 현재 아이템과 일치할 때만 위치를 갱신한다.
    TWeakObjectPtr<UObject> InventorySelectionBarItem;
    TWeakObjectPtr<UUserWidget> InventorySelectionBarEntry;
    TOptional<FVector2D> InventorySelectionBarPosition;
    TOptional<FVector2D> InventorySelectionBarStart;
    float InventorySelectionBarElapsed = 0.0f;
    float InventorySelectionBarBlinkElapsed = 0.0f;
    FTerWidgetOpacityTrack InventorySelectionBlinkTrack;
    bool bInventorySelectionBarAppearing = false;
    bool bInventorySelectionBarDisappearing = false;
    float PowerFillCurrent = 0.0f;
    FLinearColor PowerPreviewColor = FLinearColor::White;
    float PowerFillStart = 0.0f;
    float PowerFillTarget = 0.0f;
    float PowerFillElapsed = 0.0f;
    bool bPowerFillMoving = false;

    // --- 모듈 전환 상태 -----------------------------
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

    UPROPERTY(Transient, NonTransactional)
    TArray<TObjectPtr<UTerInventoryModuleSocketItem>> ModuleSocketItems;

    // 음수면 대기 없음. 재호출 시 마지막 Close 기준으로 갱신한다.
    float ModuleSocketCloseRemaining = -1.0f;

    // --- 몸체 표시 상태와 공유 자원 -----------------------------
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> BodyOutlineMID;
    FLinearColor AppliedOutlineColor;
    float AppliedOutlineThickness = -1.f;
    bool bOutlineParametersApplied = false;

    TWeakObjectPtr<UTerInventoryScreen> MenuOwner;
    TWeakObjectPtr<UCameraComponent> BodyOutlineCamera;
    TWeakObjectPtr<APawn> BodyOutlinePawn;
    TArray<FTerInventoryOutlineMeshState> OutlineMeshes;
    float PreviousPostProcessWeight = 0.0f;
    int32 BodyStencil = 0;
};
