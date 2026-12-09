#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Player/TerRespawnTypes.h"
#include "TerEventUIPayload.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventShowPopupPayload
{
	GENERATED_BODY()

	/** UI-owned content identifier; may identify training or any other popup content. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Popup Action")
	FName PopupId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventShowHintPayload
{
	GENERATED_BODY()

	/** RowName in the control hint content table (the row also sets how long it stays). None hides the current hint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hint Action")
	FName HintId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventFeatureLockPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Feature Access Action", meta=(Categories="Ter.Feature"))
	FGameplayTag Feature;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventProfileUnlockPayload
{
	GENERATED_BODY()

	/** Account-level unlock kept in the profile slot (survives Continue rewinds and New Game). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Profile Unlock Action", meta=(Categories="Ter.Unlock"))
	FGameplayTag Unlock;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEventDeathOutcomePayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Death Outcome Action")
	ETerDeathOutcome Outcome = ETerDeathOutcome::Respawn;
};
