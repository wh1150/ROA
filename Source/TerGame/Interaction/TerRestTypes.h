#pragma once

#include "CoreMinimal.h"
#include "TerRestTypes.generated.h"

class AActor;
class ATerCharacter;
class ATerPlayerState;
class UAnimMontage;
class UTerGameplayAbility_Rest;

/** Resolved world-space capsule transforms, fixed for the duration of a rest session. */
struct TERGAME_API FTerRestPlacement
{
	FTransform Approach = FTransform::Identity;
	FTransform Seat = FTransform::Identity;
	TObjectPtr<UAnimMontage> SitDownMontage = nullptr;
};

UENUM(BlueprintType)
enum class ETerRestPresentationEvent : uint8
{
	CoverStarted,
	Covered,
	RevealStarted,
	Revealed,
	Aborted,
	RestStarted,
	RestEnded,
	RiseStarted,
	MenuReady
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerRestPointActivatedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Rest")
	TObjectPtr<ATerPlayerState> PlayerState = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Rest")
	TObjectPtr<AActor> RestPoint = nullptr;
};

/** Transient, player-scoped presentation signal on Ter.Player.Message.Rest.Presentation. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerRestPresentationMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Rest")
	TObjectPtr<ATerPlayerState> PlayerState = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Rest")
	TObjectPtr<ATerCharacter> Character = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Rest")
	TObjectPtr<AActor> RestPoint = nullptr;

	/** Return this exact session to NotifyFogCovered/NotifyFogRevealed. Old sessions reject signals. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|Rest")
	TObjectPtr<UTerGameplayAbility_Rest> Session = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|Rest")
	ETerRestPresentationEvent Event = ETerRestPresentationEvent::Aborted;

	/** Presentation must finish within this duration; code uses it as a missing-signal fallback. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|Rest")
	float FallbackDuration = 0.0f;

	/** Respawn/load already owns the screen cover; do not add a second fog overlay. */
	UPROPERTY(BlueprintReadOnly, Category="Ter|Rest")
	bool bExternalPresentation = false;
};
