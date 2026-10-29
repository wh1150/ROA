#pragma once

#include "CoreMinimal.h"
#include "TerPortalTypes.generated.h"

class ATerCharacter;
class ATerPlayerState;
class UTerGameplayAbility_Portal;

UENUM(BlueprintType)
enum class ETerPortalPresentationEvent : uint8
{
	CoverStarted,
	Covered,
	RevealStarted,
	Revealed,
	Aborted
};

/** Local presentation only. Rest camera/processing messages are never emitted by portals. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerPortalPresentationMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Portal")
	TObjectPtr<ATerPlayerState> PlayerState = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Portal")
	TObjectPtr<ATerCharacter> Character = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Portal")
	TObjectPtr<UTerGameplayAbility_Portal> Session = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Portal")
	ETerPortalPresentationEvent Event = ETerPortalPresentationEvent::Aborted;

	/** Actual playback duration for CoverStarted/RevealStarted, authored by the portal action. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|Portal")
	float Duration = 0.0f;
};
