#pragma once

#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "World/Event/TerEventActivatable.h"
#include "TerEventActiveActor.generated.h"

struct FTerWorldResetMessage;

/** Owns transient activation and reset lifetime; Blueprint owns collision and presentation. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API ATerEventActiveActor : public AActor, public ITerEventActivatable
{
	GENERATED_BODY()

public:
	ATerEventActiveActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void SetEventActive_Implementation(bool bActive, bool bImmediate) override;
	virtual bool IsEventActive_Implementation() const override;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|World Event")
	bool bStartActive = true;

	/** Restore bStartActive on World Reset; disabling keeps the current activation state. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|World Event")
	bool bRestoreOnWorldReset = true;

	/** Called once at startup, then only on actual changes. Immediate skips authored transitions. */
	UFUNCTION(BlueprintNativeEvent, Category="Ter|World Event")
	void OnEventActiveChanged(bool bActive, bool bImmediate);
	virtual void OnEventActiveChanged_Implementation(bool bActive, bool bImmediate);

	/** Restores the authored start state; overrides must preserve World and lifetime checks. */
	virtual void HandleWorldReset(FGameplayTag Channel, const FTerWorldResetMessage& Message);

private:
	UPROPERTY(Transient)
	bool bEventActive = true;

	bool bEndingPlay = false;
	FGameplayMessageListenerHandle ResetListener;
};
