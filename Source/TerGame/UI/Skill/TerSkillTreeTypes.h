#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "Styling/SlateBrush.h"
#include "TerSkillTreeTypes.generated.h"

class UTerSkillDetailWidget;
class UTerSkillNodeWidget;

namespace TerSkillUIMessages
{
    UE_DECLARE_GAMEPLAY_TAG_EXTERN(DetailSelectionChanged);
}

USTRUCT()
struct FTerSkillDetailSelectionMessage
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<UTerSkillDetailWidget> Target;

    UPROPERTY()
    TObjectPtr<UTerSkillNodeWidget> Node;
};

// --- 스킬트리 노드의 표시 상태.
UENUM(BlueprintType)
enum class ETerSkillNodeState : uint8
{
    Locked UMETA(DisplayName="Locked (배우지 못함)"),
    Available UMETA(DisplayName="Available (배울 수 있음)"),
    Learned UMETA(DisplayName="Learned (배움)")
};

// --- 스킬트리 화면 시점. Idle = 트리 전체 보기, Focus = 선택 노드로 확대.
UENUM(BlueprintType)
enum class ETerSkillTreeViewMode : uint8
{
    Idle UMETA(DisplayName="Idle (전체 보기)"),
    Focus UMETA(DisplayName="Focus (선택 노드 확대)")
};

class USoundBase;

// --- 스킬 UI 사운드 하나. Sound Tag가 있으면 사운드 카탈로그(프로젝트 표준)로, 없으면 Sound 에셋을 직접 재생한다.
// --- 둘 다 일시정지 중에도 들리는 UI 사운드로 재생한다. 볼륨 옵션을 따르려면 Sound 에셋에 UI 사운드 클래스를 지정한다.
USTRUCT(BlueprintType)
struct FTerSkillUISound
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound", meta=(Categories="Ter.Sound"))
    FGameplayTag SoundTag;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sound")
    TObjectPtr<USoundBase> Sound;
};

namespace TerSkillUI
{
    TERGAME_API void PlaySound(const UObject* WorldContext, const FTerSkillUISound& UISound);
}

// --- 스킬 화면 상세 패널 배치.
UENUM(BlueprintType)
enum class ETerSkillDetailPlacement : uint8
{
    Docked UMETA(DisplayName="Docked (화면 한쪽에 고정)"),
    FollowNode UMETA(DisplayName="Follow Node (선택 노드 옆을 따라감)"),
    NodeOffset UMETA(DisplayName="Node Offset (노드마다 정한 Detail Offset만큼 이동)")
};

// --- 연결선 모양.
UENUM(BlueprintType)
enum class ETerSkillLineStyle : uint8
{
    Orthogonal UMETA(DisplayName="Orthogonal (직각으로 꺾임)"),
    Straight UMETA(DisplayName="Straight (노드끼리 직선)"),
    Trace UMETA(DisplayName="Trace (기판 배선처럼 45도로 꺾임)")
};

// --- 노드 테두리 모양. 연결선이 이 테두리에서 시작·끝나도록 맞춘다.
UENUM(BlueprintType)
enum class ETerSkillNodeShape : uint8
{
    Circle UMETA(DisplayName="Circle (원)"),
    HexagonPointy UMETA(DisplayName="Hexagon Pointy (위가 뾰족한 육각)"),
    HexagonFlat UMETA(DisplayName="Hexagon Flat (위가 평평한 육각)")
};

// --- 상태별 외형. 트리 위젯이 소유하고 모든 노드에 같은 값을 적용한다.
USTRUCT(BlueprintType)
struct FTerSkillNodeStyle
{
    GENERATED_BODY()

    // --- 원형 커버 브러시. 리소스가 비어 있으면 노드 BP에 지정한 커버를 유지하고 색만 바꾼다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node")
    FSlateBrush CoverBrush;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node")
    FLinearColor CoverTint = FLinearColor::White;

    // --- 아이콘에 곱하는 색. 밝기·투명도 조절용이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node")
    FLinearColor IconTint = FLinearColor::White;

    // --- 켜면 아이콘에 트리의 카테고리 색(Category Colors)을 곱한다. 아이콘 텍스처는 무채색이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node")
    bool bTintIconWithCategory = false;

    // --- 켜면 테두리를 카테고리 색으로, 끄면 Outline Color로 칠한다. 둘 다 Cover Tint가 곱해진다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node")
    bool bOutlineUsesCategoryColor = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node", meta=(EditCondition="!bOutlineUsesCategoryColor"))
    FLinearColor OutlineColor = FLinearColor(0.55f, 0.55f, 0.55f, 1.0f);

    // --- 커버가 프레임 머티리얼(M_UI_SkillHexFrame처럼 Fill/Outline 파라미터가 있는 머티리얼)일 때 안쪽 채움 색. 알파는 채움 진하기다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node")
    FLinearColor FillColor = FLinearColor(0.03f, 0.04f, 0.05f, 0.85f);

    // --- 이 상태의 노드로 들어오는 연결선 색.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node")
    FLinearColor LineColor = FLinearColor::White;
};
