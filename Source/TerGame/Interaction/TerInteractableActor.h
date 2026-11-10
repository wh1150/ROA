#pragma once

#include "World/Event/TerEventActiveActor.h"
#include "Interaction/TerInteractable.h"
#include "TerInteractableActor.generated.h"

class UBoxComponent;
class UTerInteractionAction;
class UTerScannableComponent;

UENUM(BlueprintType)
enum class ETerInteractionApproachMode : uint8
{
	None,
	FixedTransform,
	RestSeat
};

UCLASS(Abstract, Blueprintable)
class TERGAME_API ATerInteractableActor : public ATerEventActiveActor, public ITerInteractable
{
	GENERATED_BODY()

public:
	ATerInteractableActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	virtual bool CanInteract_Implementation(const ATerCharacter* Interactor) const override;
	virtual bool RequiresInteractionApproach_Implementation(const ATerCharacter* Interactor, const FTerInteractionOption& Option) const override;
	virtual bool TryGetInteractionApproachTransform_Implementation(const ATerCharacter* Interactor, const FTerInteractionOption& Option, FTransform& OutTransform) const override;
	virtual void GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const override;
	virtual bool ExecuteInteractionOption_Implementation(ATerCharacter* Interactor, const FTerInteractionOption& Option) override;
	/** Authored configuration only; callers must still use the interaction admission API before execution. */
	const TArray<TObjectPtr<UTerInteractionAction>>& GetConfiguredInteractionActions() const { return Actions; }

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction|Approach")
	ETerInteractionApproachMode ApproachMode = ETerInteractionApproachMode::None;

	/** Actor-local floor point and facing; place the location on the floor. Scale is ignored for the character. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Interaction|Approach", meta=(EditCondition="ApproachMode == ETerInteractionApproachMode::FixedTransform", EditConditionHides))
	FTransform ApproachTransform;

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
	void SyncScannableInfo();
	mutable FName CachedInteractionId;
	mutable FString CachedIdentity;
	mutable TMap<TWeakObjectPtr<UTerInteractionAction>, TPair<FName, FName>> StableIds;
};
