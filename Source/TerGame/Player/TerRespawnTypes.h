#pragma once

#include "CoreMinimal.h"
#include "TerRespawnTypes.generated.h"

class ATerPlayerController;

USTRUCT(BlueprintType)
struct TERGAME_API FTerRespawnInputReadyMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<ATerPlayerController> PlayerController = nullptr;

	UPROPERTY(BlueprintReadOnly)
	bool bReady = false;
};

UENUM(BlueprintType)
enum class ETerPlayerTransitionState : uint8
{
	Idle,
	FadingOut,
	Loading,
	Preparing,
	WaitingForSeat,
	WaitingForLoadingScreen,
	FadingIn,
	Failed,
	WaitingForWorldRestore
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerTransitionMessage
{
	GENERATED_BODY()
	
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<ATerPlayerController> PlayerController = nullptr;
	
	UPROPERTY(BlueprintReadOnly)
	ETerPlayerTransitionState State = ETerPlayerTransitionState::Idle;
	
	UPROPERTY(BlueprintReadOnly)
	bool bFromLoad = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerScreenFadeMessage
{
	GENERATED_BODY()
	
	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<ATerPlayerController> PlayerController = nullptr;
	
	UPROPERTY(BlueprintReadOnly)
	bool bCovered = false;
	
	UPROPERTY(BlueprintReadOnly)
	bool bCancelled = false;
};
