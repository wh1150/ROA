#pragma once

#include "Interaction/Action/TerInteractionAction.h"
#include "TerInteractionAction_Rest.generated.h"

UENUM(BlueprintType)
enum class ETerRestEffectTiming : uint8
{
	Enter,
	Exit
};

/** One immediately-requested effect in a rest interaction. */
UCLASS(Abstract, Blueprintable, EditInlineNew, DefaultToInstanced)
class TERGAME_API UTerRestEffect : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override;

	UFUNCTION(BlueprintNativeEvent, Category="Ter|Rest")
	void Apply(ATerCharacter* Interactor, AActor* Target);

	ETerRestEffectTiming GetTiming() const { return Timing; }

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="RestEffect")
	ETerRestEffectTiming Timing = ETerRestEffectTiming::Enter;
};

/** Requests the managed AutoSave slot. Save completion remains owned by the save subsystem. */
UCLASS(Blueprintable, EditInlineNew)
class TERGAME_API UTerRestEffect_AutoSave : public UTerRestEffect
{
	GENERATED_BODY()

public:
	virtual void Apply_Implementation(ATerCharacter* Interactor, AActor* Target) override;
};

/** Refills all inventory items with a Rechargeable Fragment to their current stage capacity. */
UCLASS(Blueprintable, EditInlineNew)
class TERGAME_API UTerRestEffect_RefillItemCharges : public UTerRestEffect
{
	GENERATED_BODY()

public:
	virtual void Apply_Implementation(ATerCharacter* Interactor, AActor* Target) override;
};

/** Applies authored rest effects in order without waiting between asynchronous effects. */
UCLASS(Blueprintable, EditInlineNew)
class TERGAME_API UTerInteractionAction_Rest : public UTerInteractionAction
{
	GENERATED_BODY()

public:
	UTerInteractionAction_Rest();

	virtual bool CanExecute_Implementation(const ATerCharacter* Interactor, const AActor* Target) const override;
	virtual void Execute_Implementation(ATerCharacter* Interactor, AActor* Target) override;

protected:
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category="RestAction")
	TArray<TObjectPtr<UTerRestEffect>> Effects;

private:
	void ApplyEffects(ETerRestEffectTiming Timing, ATerCharacter* Interactor, AActor* Target);
};
