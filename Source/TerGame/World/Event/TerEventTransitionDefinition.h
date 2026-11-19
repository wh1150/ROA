#pragma once

#include "World/Streaming/TerWorldStreamingDefinition.h"
#include "World/Event/TerEventRole.h"
#include "TerEventTransitionDefinition.generated.h"

class ATerAreaTransitionPresenter;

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
