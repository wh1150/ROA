#pragma once

#include "CoreMinimal.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "GameplayTagContainer.h"
#include "World/Event/TerEventRole.h"
#include "TerEventTrainingPayload.generated.h"

/** v1 payload of Ter.Dialogue.Action.Event.Combat.TrainingDemo. Requires WaitForCompletion. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEventTrainingDemoPayload
{
	GENERATED_BODY()

	/** Exactly one actor implementing the training dummy interface. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Training Demo")
	FTerEventRole DummyRole;

	/** Key of the dummy's authored attack montage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Training Demo")
	FName AttackId;

	/** QTE cue placed in that montage just before the hit window. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Training Demo", meta=(Categories="Ter.QTE.Cue"))
	FGameplayTag CueTag;

	/** Tag the player's ability system gains for the right input (e.g. Ter.Player.State.Action.Dash / .Guard). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Training Demo")
	FGameplayTag InputTag;

	/** Dodged (just dodge) or PerfectGuard; the real judgement must report it against the dummy. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Training Demo")
	ETerDamageDefenseResult ExpectedResult = ETerDamageDefenseResult::Dodged;

	/** UI-owned prompt content shown while time is stopped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Training Demo")
	FName PromptId;

	/** The demo fails after this many attacks without the expected result. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Training Demo", meta=(ClampMin="1"))
	int32 MaxAttempts = 3;
};
