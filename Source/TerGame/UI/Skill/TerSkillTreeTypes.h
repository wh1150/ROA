#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "TerSkillTreeTypes.generated.h"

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

    // --- 이 상태의 노드로 들어오는 연결선 색.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill Node")
    FLinearColor LineColor = FLinearColor::White;
};
