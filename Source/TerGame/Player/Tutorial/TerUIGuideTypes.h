#pragma once

#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "TerUIGuideTypes.generated.h"

class ATerPlayerState;

USTRUCT(BlueprintType)
struct TERGAME_API FTerUIGuideAllowance
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide", meta=(Categories="Ter.UI.Action"))
	FGameplayTag Action;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide")
	FName TargetId;
};

// --- 텍스트 박스를 위젯의 어느 쪽에 붙일지.
UENUM(BlueprintType)
enum class ETerUIGuideAttachSide : uint8
{
	Above,
	Below,
	Left,
	Right
};

// --- 화면 비율(0~1) 사각형. 딤드 하이라이트 영역에 쓴다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerUIGuideScreenRect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide", meta=(ClampMin="0", ClampMax="1"))
	FVector2D Min = FVector2D(0.4, 0.4);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide", meta=(ClampMin="0", ClampMax="1"))
	FVector2D Max = FVector2D(0.6, 0.6);
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerUIGuideStep
{
	GENERATED_BODY()

	// --- 하이라이트 영역 최대 개수(딤드 머티리얼 파라미터 수).
	static constexpr int32 MaxHighlights = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide", meta=(MultiLine="true"))
	FText Text;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide|Text Box", meta=(ToolTip="텍스트 박스를 대상 화면의 위젯에 붙입니다. 끄면 Text Screen Position에 놓습니다."))
	bool bAttachToWidget = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide|Text Box", meta=(EditCondition="bAttachToWidget", ToolTip="가이드 행 Screen 화면 WBP 안의 위젯 이름. 점으로 하위 WBP에 들어갑니다(예: SkillDetail.CostButton). 스킬 화면은 스킬 태그 이름으로 노드를 찾습니다. 찾지 못하면 Text Screen Position에 표시하고 경고를 남깁니다."))
	FName TargetWidget;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide|Text Box", meta=(EditCondition="bAttachToWidget"))
	ETerUIGuideAttachSide AttachSide = ETerUIGuideAttachSide::Below;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide|Text Box", meta=(EditCondition="bAttachToWidget", ClampMin="0", ToolTip="위젯과 텍스트 박스 사이 간격(px)."))
	float AttachPadding = 16.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide|Text Box", meta=(EditCondition="!bAttachToWidget", ToolTip="화면 비율(0~1). 텍스트 박스 가운데가 이 위치에 옵니다."))
	FVector2D TextScreenPosition = FVector2D(0.5, 0.5);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide|Text Box", meta=(ClampMin="0", ToolTip="텍스트 박스 너비·높이(px). 축별로 0이면 내용에 맞춥니다."))
	FVector2D TextBoxSize = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide")
	FTerUIGuideAllowance CompleteOn;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide|Dim", meta=(ToolTip="설명 단계에서만 적용"))
	bool bDimBackground = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide|Dim", meta=(EditCondition="bDimBackground", ToolTip="딤드를 걷어낼 화면 비율(0~1) 영역. 최대 4개, 넘으면 앞 4개만 씁니다."))
	TArray<FTerUIGuideScreenRect> Highlights;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerUIGuideRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide", meta=(Categories="Ter.UI.Screen"))
	FGameplayTag Screen;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide")
	TArray<FTerUIGuideStep> Steps;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerUIGuideChangedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="UI Guide")
	TObjectPtr<ATerPlayerState> PlayerState = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="UI Guide")
	FName GuideId;

	UPROPERTY(BlueprintReadOnly, Category="UI Guide")
	int32 StepIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="UI Guide")
	bool bEnded = false;
};
