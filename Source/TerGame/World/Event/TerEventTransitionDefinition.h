#pragma once

#include "GameplayTagContainer.h"
#include "World/Streaming/TerWorldStreamingDefinition.h"
#include "World/Event/TerEventRole.h"
#include "TerEventTransitionDefinition.generated.h"

class ATerAreaTransitionPresenter;
class UWorld;

UCLASS(BlueprintType)
class TERGAME_API UTerEventTransitionDefinition : public UTerWorldStreamingDefinition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Area Transition")
	TSoftClassPtr<ATerAreaTransitionPresenter> PresenterClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Area Transition", meta=(ClampMin="0", Units="s"))
	float RevealDelay = 1.0f;

	/** Absolute streaming limit from Action receipt, including preparation and cover. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Area Transition", meta=(ClampMin="0.1", Units="s"))
	float StreamingWaitTimeout = 20.0f;

	/** Maximum post-commit wait for GC start and incremental purge completion. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Area Transition", meta=(ClampMin="0.1", Units="s"))
	float GarbageCollectionTimeout = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Area Transition", meta=(ClampMin="0.1", Units="s"))
	float PhaseTimeout = 10.0f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventTransitionPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Area Transition")
	TSoftObjectPtr<UTerEventTransitionDefinition> Definition;

	/** Optional; None changes the environment without moving the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Area Transition")
	FTerEventRole MoveTargetRole;
};

UENUM(BlueprintType)
enum class ETerEventTransitionWaitPhase : uint8
{
	RevealStarted UMETA(DisplayName="공개 시작"),
	Finished UMETA(DisplayName="종료")
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventWaitTransitionPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wait Transition")
	ETerEventTransitionWaitPhase Phase = ETerEventTransitionWaitPhase::RevealStarted;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventMovePlayerPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Move Player")
	FTerEventRole TargetRole;
};

/** Transition.OpenLevel payload (schema version 1). */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventOpenLevelPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Open Level")
	TSoftObjectPtr<UWorld> Map;

	/** Camera fade to black before the map opens; the screen stays black until the loading screen covers it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Open Level", meta=(ClampMin="0.0", Units="s"))
	float FadeOutDuration = 1.5f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventSetReturnRestPayload
{
	GENERATED_BODY()

	/** RestCatalog PointTags entry that Continue resumes at (seated, like a normal rest load). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Set Return Rest", meta=(Categories="Ter.Rest.Point"))
	FGameplayTag RestPoint;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventReturnToTitlePayload
{
	GENERATED_BODY()

	/** Camera fade to black before leaving; the screen stays black until the title map loads. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Return To Title", meta=(ClampMin="0.0", Units="s"))
	float FadeOutDuration = 1.5f;
};
