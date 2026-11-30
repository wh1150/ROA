#pragma once

#include "CoreMinimal.h"
#include "TerInteractionTypes.generated.h"

class AActor;
class APawn;
class APlayerController;
class UAnimMontage;
class UTerInteractionAction;

UENUM(BlueprintType)
enum class ETerInteractionApproachMode : uint8
{
	Instant,
	Radius,
	Points
};

/** Actor-local approach XY/facing (Z ignored), and authored arrival floor position/facing. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerInteractionApproachPoint
{
	GENERATED_BODY()

	/** Only local X/Y and facing are used. Ground height is resolved when selecting a point. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Approach")
	FTransform ApproachTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Approach")
	bool bUseArrival = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Approach", meta=(EditCondition="bUseArrival", EditConditionHides))
	FTransform ArrivalTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Approach")
	TObjectPtr<UAnimMontage> Montage;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerInteractionApproachSpeeds
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Approach", meta=(ClampMin="1.0", Units="cm/s"))
	float MoveSpeed = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Approach", meta=(ClampMin="1.0", Units="cm/s"))
	float CorrectionSpeed = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Approach", meta=(ClampMin="1.0", Units="deg/s"))
	float FinalTurnSpeed = 90.0f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerInteractionApproachSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Approach")
	ETerInteractionApproachMode Mode = ETerInteractionApproachMode::Instant;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Approach",
		meta=(ClampMin="1.0", EditCondition="Mode == ETerInteractionApproachMode::Radius", EditConditionHides))
	float Radius = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Approach",
		meta=(EditCondition="Mode == ETerInteractionApproachMode::Points", EditConditionHides))
	TArray<FTerInteractionApproachPoint> Points;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Approach",
		meta=(ClampMin="1.0", EditCondition="Mode == ETerInteractionApproachMode::Points", EditConditionHides))
	float PointAcceptanceRadius = 25.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Approach",
		meta=(EditCondition="Mode != ETerInteractionApproachMode::Instant", EditConditionHides))
	FTerInteractionApproachSpeeds Speeds;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Approach",
		meta=(EditCondition="Mode != ETerInteractionApproachMode::Points", EditConditionHides))
	TObjectPtr<UAnimMontage> Montage;
};

/** A single selection for one interaction session; transforms are world-space floor positions. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerInteractionApproachPlan
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category="Approach")
	ETerInteractionApproachMode Mode = ETerInteractionApproachMode::Instant;

	UPROPERTY(BlueprintReadWrite, Category="Approach")
	float Radius = 0.0f;

	UPROPERTY(BlueprintReadWrite, Category="Approach")
	FTransform ApproachFloor = FTransform::Identity;

	UPROPERTY(BlueprintReadWrite, Category="Approach")
	bool bHasArrival = false;

	UPROPERTY(BlueprintReadWrite, Category="Approach")
	FTransform ArrivalFloor = FTransform::Identity;

	UPROPERTY(BlueprintReadWrite, Category="Approach")
	float AcceptanceRadius = 25.0f;

	UPROPERTY(BlueprintReadWrite, Category="Approach")
	float YawAcceptanceDegrees = 10.0f;

	UPROPERTY(BlueprintReadWrite, Category="Approach")
	FTerInteractionApproachSpeeds Speeds;

	UPROPERTY(BlueprintReadWrite, Category="Approach")
	TObjectPtr<UAnimMontage> Montage;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerInteractionOption
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	TObjectPtr<AActor> Target;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	TObjectPtr<UTerInteractionAction> Action;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	FText Prompt;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	int32 Priority = 0;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	float HoldDuration = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	FName StableId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerInteractionPromptEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	TObjectPtr<AActor> Target;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	FText Prompt;

	// --- 위쪽 행동명과 아래쪽 대상 설명. 위젯은 표시 데이터만 바인딩한다.
	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	FText ActionText;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	FText Description;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	float HoldDuration = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	bool bSelected = false;

	// --- 주변 대상 중 실행 가능한 옵션이 있는 경우에만 리드라인·입력 안내를 표시한다.
	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	bool bCanInteract = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerInteractionPromptMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	TObjectPtr<APawn> SourcePawn;

	// --- 락온 또는 인벤토리 중에는 안내만 숨긴다. 실제 상호작용 옵션은 유지한다.
	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	bool bPresentationSuppressed = false;

	// --- 범위 내 대상당 한 항목. 실행 불가 대상도 모서리 표시를 위해 포함한다.
	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	TArray<FTerInteractionPromptEntry> NearbyTargets;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	TArray<FTerInteractionPromptEntry> Entries;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	int32 SelectedIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	int32 WindowOffset = 0;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Interaction")
	int32 TotalOptionCount = 0;
};

USTRUCT()
struct TERGAME_API FTerInteractionPromptRequest
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<APlayerController> PlayerController;
};
