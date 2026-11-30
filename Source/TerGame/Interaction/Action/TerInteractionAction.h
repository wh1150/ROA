#pragma once

#include "CoreMinimal.h"
#include "Interaction/TerInteractionTypes.h"
#include "UObject/Object.h"
#include "TerInteractionAction.generated.h"

class AActor;
class ATerCharacter;

enum class ETerInteractionExecutionMode : uint8
{
	Generic,
	Delegated
};

UCLASS(Abstract, Blueprintable, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerInteractionAction : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override;
	virtual ETerInteractionExecutionMode GetExecutionMode() const;
	virtual bool ShouldBroadcastCompleted() const;

	UFUNCTION(BlueprintNativeEvent, Category="Ter|Interaction")
	bool CanExecute(const ATerCharacter* Interactor, const AActor* Target) const;

	UFUNCTION(BlueprintNativeEvent, Category="Ter|Interaction")
	bool Execute(ATerCharacter* Interactor, AActor* Target);

	FText GetVerb() const { return Verb; }
	int32 GetPriority() const { return Priority; }
	float GetHoldDuration() const { return HoldDuration; }

	const FTerInteractionApproachSettings& GetApproach() const
	{
		return Approach;
	}

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

protected:
	friend class ATerInteractableActor;

	virtual void OnTargetBeginPlay(AActor* Target);
	virtual void OnTargetEndPlay();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Action")
	FText Verb;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Action")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Action", meta=(ClampMin="0.0"))
	float HoldDuration = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Approach")
	FTerInteractionApproachSettings Approach;
};
