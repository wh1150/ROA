#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "UI/TargetInfo/TerArmorShieldTypes.h"
#include "TerTargetInfoComponent.generated.h"

class UMeshComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UTerTargetInfoViewModel;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerTargetInfoChanged);

// ---------------- Armor 데이터 ----------------
// --- Armor information authored directly in TargetInfo's BP list.
USTRUCT(BlueprintType)
struct FTerTargetArmorBinding
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor",
        meta = (ToolTip = "이 장갑의 표시 이름입니다."))
    FText DisplayName;

    // --- BP: 한 장갑 안의 타입별 쉴드 개수. Skill → Hard → Weak 순으로 표시합니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor|Shield",
        meta = (TitleProperty = "ArmorType"))
    TArray<FTerArmorShieldValue> Shields = {
        { ETerArmorShieldType::SkillShield, 1 },
        { ETerArmorShieldType::HardShield, 1 },
        { ETerArmorShieldType::WeakShield, 1 } };

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor",
        meta = (ToolTip = "Robot의 시작 본 또는 소켓 이름입니다."))
    FName StartSocket;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor",
        meta = (ToolTip = "Robot의 종료 본 또는 소켓 이름. 시작과 같으면 부착 메시 바운드를 사용합니다."))
    FName EndSocket;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor",
        meta = (ClampMin = "1", ToolTip = "동일 소켓에 메시가 없을 때 최소 박스의 전체 크기(cm)."))
    FVector MinimumBoundsSize = FVector(10.0);
};

// ---------------- Armor 바운드 캐시 ----------------
// --- Runtime-only geometry cache for one entry in Armor List.
struct FTerArmorBoundsCache
{
    // 메시/소켓 변경 시 본·정점 경로를 다시 계산하기 위한 키
    TWeakObjectPtr<USkeletalMesh> Asset;
    FName StartSocket;
    FName EndSocket;
    // 경로의 본 인덱스 / 영향을 받는 LOD0 정점 / 진단
    TSet<int32> PathBones;
    TArray<int32> PathVertices;
    FString Error;
};

// --- Rough target data source and owner of the local Target HUD ViewModel graph.
UCLASS(ClassGroup = (Ter), meta = (BlueprintSpawnableComponent))
class TERGAME_API UTerTargetInfoComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTerTargetInfoComponent();

    // --- 속성 --------------------------------------------------------------------------------------
    // Target: 초기 정보 / 추적 메시
    // --- BP: Name displayed beside the target or at the top of the HUD.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ter|Target Info|Target|Data",
        meta = (DisplayName = "Display Name",
            ToolTip = "전체 적 또는 장갑 정보 원천의 이름입니다. 런타임 변경은 Set Display Name을 사용합니다."))
    FText DisplayName;

    // --- BP: Initial rough health. Runtime changes should use SetHealth.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ter|Target Info|Target|Data",
        meta = (ClampMin = "0",
            DisplayName = "Initial Health",
            ToolTip = "초기 러프 체력. 런타임 변경은 Set Health를 사용합니다."))
    float Health = 100.0f;

    // --- BP: Initial rough maximum health. Runtime changes should use SetHealth.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ter|Target Info|Target|Data",
        meta = (ClampMin = "1", DisplayName = "Initial Max Health", ToolTip = "초기 최대 체력. 최소 1입니다."))
    float MaxHealth = 100.0f;

    // --- BP: Explicit visible meshes on this actor; weapons and capsules are not auto-included.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ter|Target Info|Target|Bounds",
        meta = (UseComponentPicker,
            AllowedClasses = "/Script/Engine.MeshComponent",
            DisplayName = "Tracked Meshes",
            ToolTip = "전체 적 바운드에 포함할 메시 컴포넌트. 캡슐이나 무기는 자동 포함하지 않습니다."))
    TArray<FComponentReference> TrackedMeshes;

    // 정보 변경 이벤트
    UPROPERTY(BlueprintAssignable, Category = "Ter|Target Info|Target|Events",
        meta = (DisplayName = "On Info Changed", ToolTip = "이 정보 원천의 이름 또는 체력이 변경되었을 때 호출됩니다."))
    FTerTargetInfoChanged OnInfoChanged;

    UPROPERTY(BlueprintAssignable, Category = "Ter|Target Info|Armor|Events",
        meta = (DisplayName = "On Armor List Changed", ToolTip = "유효 장갑 목록이 변경되었을 때 호출됩니다."))
    FTerTargetInfoChanged OnArmorListChanged;

    // Armor: 공통 Robot 메시 / 직접 작성하는 장갑 목록
    // --- BP: Robot mesh shared by the list's bone/socket bindings.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ter|Target Info|Armor|Bounds",
        meta = (UseComponentPicker, AllowedClasses = "/Script/Engine.SkeletalMeshComponent",
            ToolTip = "Armor List의 본/소켓을 가진 Robot SkeletalMeshComponent입니다."))
    FComponentReference ArmorSocketMesh;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ter|Target Info|Armor|Sources",
        meta = (DisplayName = "Armor List", TitleProperty = "StartSocket",
            ToolTip = "장갑 이름·체력·본/소켓·최소 바운드를 직접 입력합니다. 원천 선택은 필요 없습니다."))
    TArray<FTerTargetArmorBinding> ArmorBindings;

    // --- 함수 --------------------------------------------------------------------------------------
    // Target: 이름 / 체력 / 메시 바운드
    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Target|Data")
    void SetDisplayName(const FText& NewName);

    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Target|Data")
    void SetHealth(float NewHealth, float NewMaxHealth);

    UFUNCTION(BlueprintPure, Category = "Ter|Target Info|Target|Data")
    UTerTargetInfoViewModel* GetTargetViewModel();

    UFUNCTION(BlueprintPure, Category = "Ter|Target Info|Target|Bounds")
    TArray<UMeshComponent*> GetTrackedMeshes() const;

    // --- BP: Whole-target world bounds consumed by the HUD.
    UFUNCTION(BlueprintPure, Category = "Ter|Target Info|Target|Bounds")
    virtual bool GetWorldBounds(FVector& Min, FVector& Max);

    // Armor: 장갑 목록 / 정보 / 소켓 구간 바운드
    // --- BP: Replace the armor data list; no component references or injection are required.
    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Armor|Sources")
    void SetArmorList(const TArray<FTerTargetArmorBinding>& NewArmors);

    // --- BP: Current armor data, owned entirely by this component.
    UFUNCTION(BlueprintPure, Category = "Ter|Target Info|Armor|Sources")
    TArray<FTerTargetArmorBinding> GetArmorList() const;

    // --- BP: 해당 장갑의 지정 타입 쉴드 개수를 갱신하고 HUD에 통지합니다.
    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Armor|Data")
    bool SetArmorShieldValue(int32 ArmorIndex, ETerArmorShieldType ArmorType, int32 ShieldValue);

    // --- BP: Change an armor name directly through the single information component.
    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Armor|Data")
    bool SetArmorDisplayName(int32 ArmorIndex, const FText& NewName);

    // --- BP: Bone/socket bounds for an Armor List index, without creating another component.
    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Armor|Bounds")
    bool GetArmorWorldBounds(int32 ArmorIndex, FVector& Min, FVector& Max);

    UFUNCTION(BlueprintPure, Category = "Ter|Target Info|Armor|Bounds")
    FString GetArmorBoundsError(int32 ArmorIndex) const;

    // --- BP: Clear cached bone/vertex paths after changing meshes or skin-weight profiles.
    UFUNCTION(BlueprintCallable, Category = "Ter|Target Info|Armor|Bounds")
    void RebuildBoundsCache();

protected:
    // --- 함수 --------------------------------------------------------------------------------------
    // Component 생명주기
    virtual void BeginPlay() override;

private:
    void EnsureTargetViewModel();

    UPROPERTY(Transient)
    TObjectPtr<UTerTargetInfoViewModel> TargetViewModel;

    // --- 함수 --------------------------------------------------------------------------------------
    // Armor: 메시 선택 / 본-정점 캐시 / 실제 바운드
    // --- 직접 지정한 Robot 메시 또는 추적 목록의 첫 스켈레탈 메시를 선택한다.
    USkeletalMeshComponent* GetArmorSocketMesh() const;
    // --- 두 본 사이 계층과 LOD0 영향 정점을 캐시한다.
    void BuildArmorBoundsCache(USkeletalMeshComponent* Mesh,
        const FTerTargetArmorBinding& Armor, FTerArmorBoundsCache& Cache);
    // --- 소켓/본 경로에 부착된 가시 메시의 바운드를 합친다.
    FBox GetAttachedArmorBounds(USkeletalMeshComponent* Mesh,
        const FTerTargetArmorBinding& Armor, const FTerArmorBoundsCache& Cache) const;
    // --- 현재 포즈의 스키닝 정점과 양 끝 소켓으로 바운드를 확장한다.
    bool UpdateSkinnedArmorBounds(USkeletalMeshComponent* Mesh,
        const FTerTargetArmorBinding& Armor, FTerArmorBoundsCache& Cache, FBox& Bounds);

    // --- 속성 --------------------------------------------------------------------------------------
    // Armor List 인덱스에 대응하는 런타임 전용 캐시
    TArray<FTerArmorBoundsCache> ArmorBoundsCaches;
};
