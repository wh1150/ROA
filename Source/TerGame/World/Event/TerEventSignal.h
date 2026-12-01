#pragma once

#include "GameplayTagContainer.h"
#include "UObject/Interface.h"
#include "World/Event/TerEventRole.h"
#include "TerEventSignal.generated.h"

class AActor;
class APawn;

/** Session context handed to a signal receiver. PlayerPawn can be null when the session player has no Pawn. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventSignalContext
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Event Signal")
	TObjectPtr<APawn> PlayerPawn = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Event Signal")
	TObjectPtr<AActor> HostActor = nullptr;
};

UINTERFACE(BlueprintType, Blueprintable)
class TERGAME_API UTerEventSignalReceiver : public UInterface
{
	GENERATED_BODY()
};

/** Lets a role actor (including Blueprint-only actors) run its own presentation for a World.SendSignal Action. */
class TERGAME_API ITerEventSignalReceiver
{
	GENERATED_BODY()

public:
	/** Called synchronously while the Action runs; the Action completes right after every role actor has been called. */
	UFUNCTION(BlueprintNativeEvent, Category="Ter|World Event")
	void ReceiveEventSignal(FGameplayTag Signal, const FTerEventSignalContext& Context);
};

/** World.SendSignal payload (schema version 1): a role and a signal tag only, no open values. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventSendSignalPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Action")
	FTerEventRole TargetRole;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Event Action", meta=(Categories="Ter.Event.Signal"))
	FGameplayTag Signal;
};
