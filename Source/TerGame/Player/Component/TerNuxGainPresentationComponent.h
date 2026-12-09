#pragma once

#include "Components/ActorComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerNuxGainPresentationComponent.generated.h"

class ACharacter;
class ATerPlayerState;
class UNiagaraComponent;
class UTerNuxGainPresentationSettings;
struct FTerNuxGainedMessage;

UCLASS(Blueprintable, ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerNuxGainPresentationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerNuxGainPresentationComponent();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Currency")
	void OnNuxArrived(int32 Amount);

private:
	struct FFlight
	{
		TWeakObjectPtr<ATerPlayerState> PlayerState;
		TWeakObjectPtr<UNiagaraComponent> Effect;
		FVector SourceLocation = FVector::ZeroVector;
		FVector ControlPoint = FVector::ZeroVector;
		double StartTime = 0.0;
		float FlightTime = 0.0f;
		double SpiralPhase = 0.0;
		int32 Amount = 0;
	};

	void HandleNuxGained(FGameplayTag Channel, const FTerNuxGainedMessage& Message);
	FVector GetTargetLocation(const ACharacter& Character) const;
	void PresentArrival(ATerPlayerState& PlayerState, int32 Amount);

	UPROPERTY(EditDefaultsOnly, Category="Ter|Currency")
	TObjectPtr<UTerNuxGainPresentationSettings> Settings;

	FGameplayMessageListenerHandle NuxGainedListener;
	TArray<FFlight> Flights;
	TArray<TWeakObjectPtr<UNiagaraComponent>> BurstEffects;
	bool bEndingPlay = false;
};
