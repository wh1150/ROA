#pragma once

#include "Interaction/Action/TerInteractionAction.h"
#include "TerInteractionAction_Portal.generated.h"

/** Authored same-world destination; runtime state belongs to the portal ability. */
UCLASS(Blueprintable, EditInlineNew)
class TERGAME_API UTerInteractionAction_Portal : public UTerInteractionAction
{
	GENERATED_BODY()

public:
	UTerInteractionAction_Portal();
	virtual bool CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const override;
	virtual bool Execute_Implementation(ATerCharacter* Interactor, AActor* Target) override;
	virtual ETerInteractionExecutionMode GetExecutionMode() const override;
	virtual bool ShouldBroadcastCompleted() const override;
	bool TryGetDestination(const ATerCharacter* Interactor, const AActor* Target, FTransform& OutTransform) const;

	/** Floor point and facing relative to the portal itself. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Portal|Destination", meta=(MakeEditWidget))
	FTransform DestinationTransform;

	/** Actual cover animation duration. Serialized name is retained for existing authored actions. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Portal|Fog", meta=(DisplayName="Cover Duration", ClampMin="0.1", Units="s"))
	float CoverTimeout = 1.0f;

	/** Actual reveal animation duration, excluding CoveredHoldDuration. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Portal|Fog", meta=(DisplayName="Reveal Duration", ClampMin="0.1", Units="s"))
	float RevealTimeout = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Portal|Fog", meta=(ClampMin="0.0", Units="s"))
	float CoveredHoldDuration = 0.5f;
};
