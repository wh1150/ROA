#pragma once

#include "CoreMinimal.h"
#include "World/Event/TerEventRole.h"
#include "TerEventCinematicPayload.generated.h"

class ULevelSequence;
class UTerWorldStreamingDefinition;

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventCinematicPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Cinematic")
	TSoftObjectPtr<ULevelSequence> Sequence;

	/** None uses the authored world origin. A named role must resolve to exactly one actor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Cinematic")
	FTerEventRole OriginRole;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Cinematic", meta=(ClampMin="0.0", Units="s"))
	float ReturnFadeDuration = 0.2f;

	/** Optional hidden preload targets. None preserves the previous PlayCinematic behavior. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Cinematic")
	TSoftObjectPtr<UTerWorldStreamingDefinition> LoadingTargets;
};
