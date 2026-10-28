#pragma once

#include "CoreMinimal.h"
#include "TerLeaveGameTypes.generated.h"

class ATerPlayerController;

UENUM(BlueprintType)
enum class ETerLeaveGameAction : uint8
{
	ReturnToTitle,
	Quit
};

UENUM(BlueprintType)
enum class ETerLeaveGameState : uint8
{
	Idle,
	Saving,
	SaveFailed,
	Proceeding
};

/** Transient local UI state on Ter.Player.Message.LeaveGame.StateChanged. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerLeaveGameStateMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|UI|LeaveGame")
	TObjectPtr<ATerPlayerController> PlayerController = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|UI|LeaveGame")
	TObjectPtr<UObject> RequestOwner = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Ter|UI|LeaveGame")
	ETerLeaveGameState State = ETerLeaveGameState::Idle;
};
