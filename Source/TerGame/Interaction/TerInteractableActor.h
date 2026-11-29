#pragma once

#include "World/Event/TerEventActiveActor.h"
#include "Interaction/TerInteractable.h"
#include "TerInteractableActor.generated.h"

class UBoxComponent;
class UTerInteractionAction;
class UTerScannableComponent;

UCLASS(Abstract, Blueprintable)
class TERGAME_API ATerInteractableActor : public ATerEventActiveActor, public ITerInteractable
{
	GENERATED_BODY()

public:
	ATerInteractableActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual bool CanInteract_Implementation(const ATerCharacter* Interactor) const override;
	virtual bool TryGetInteractionApproachPlan_Implementation(const ATerCharacter* Interactor,
		const FTerInteractionOption& Option, FTerInteractionApproachPlan& OutPlan) const override;
	const TArray<FTerInteractionApproachPoint>& GetApproachPoints() const
	{
		return ApproachPoints;
	}

	float GetPointAcceptanceRadius() const
	{
		return PointAcceptanceRadius;
	}

	const FTerInteractionApproachSpeeds& GetApproachSpeeds() const
	{
		return ApproachSpeeds;
	}

#if WITH_EDITOR
	virtual void GetActorDescProperties(FPropertyPairsMap& PropertyPairsMap) const override;
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
	virtual void GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const override;
	virtual bool ExecuteInteractionOption_Implementation(ATerCharacter* Interactor, const FTerInteractionOption& Option) override;
	/** Authored configuration only; callers must still use the interaction admission API before execution. */
	const TArray<TObjectPtr<UTerInteractionAction>>& GetConfiguredInteractionActions() const { return Actions; }

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction|Approach")
	ETerInteractionApproachMode ApproachMode = ETerInteractionApproachMode::Instant;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction|Approach", meta=(ClampMin="1.0", EditCondition="ApproachMode == ETerInteractionApproachMode::Radius", EditConditionHides))
	float ApproachRadius = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction|Approach", meta=(EditCondition="ApproachMode == ETerInteractionApproachMode::Points", EditConditionHides))
	TArray<FTerInteractionApproachPoint> ApproachPoints;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction|Approach", meta=(ClampMin="1.0", EditCondition="ApproachMode == ETerInteractionApproachMode::Points", EditConditionHides))
	float PointAcceptanceRadius = 25.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction|Approach",
		meta=(EditCondition="ApproachMode != ETerInteractionApproachMode::Instant", EditConditionHides))
	FTerInteractionApproachSpeeds ApproachSpeeds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Interaction")
	TObjectPtr<UBoxComponent> InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Scan")
	TObjectPtr<UTerScannableComponent> ScannableComponent;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction")
	FText DisplayNameText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction", meta=(MultiLine="true"))
	FText DescriptionText;

	/** Optional readable interaction name. Permanent save identity belongs to WorldProgressComponent. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction")
	FName InteractionId;

	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category="Ter|Interaction")
	TArray<TObjectPtr<UTerInteractionAction>> Actions;

private:
#if WITH_EDITOR
	void RebuildApproachPreview();
#endif

	void SyncScannableInfo();
	mutable FName CachedInteractionId;
	mutable FString CachedIdentity;
	mutable TMap<TWeakObjectPtr<UTerInteractionAction>, TPair<FName, FName>> StableIds;
};
