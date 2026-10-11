#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TerInteractionAction.generated.h"

class AActor;
class ATerCharacter;
class UAnimMontage;

UCLASS(Abstract, Blueprintable, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerInteractionAction : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override;

	UFUNCTION(BlueprintNativeEvent, Category="Ter|Interaction")
	bool CanExecute(const ATerCharacter* Interactor, const AActor* Target) const;

	UFUNCTION(BlueprintNativeEvent, Category="Ter|Interaction")
	void Execute(ATerCharacter* Interactor, AActor* Target);

	FText GetVerb() const { return Verb; }
	int32 GetPriority() const { return Priority; }
	float GetHoldDuration() const { return HoldDuration; }
	UAnimMontage* GetMontage() const { return Montage; }

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction")
	FText Verb;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction")
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction", meta=(ClampMin="0.0"))
	float HoldDuration = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction")
	TObjectPtr<UAnimMontage> Montage;
};
