#pragma once

#include "Engine/DataAsset.h"
#include "TerNuxGainPresentationSettings.generated.h"

class UNiagaraSystem;

UCLASS(BlueprintType)
class TERGAME_API UTerNuxGainPresentationSettings : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="NUX|Flight")
	TObjectPtr<UNiagaraSystem> FlightSystem;

	UPROPERTY(EditAnywhere, Category="NUX|Burst")
	TObjectPtr<UNiagaraSystem> BurstSystem;

	UPROPERTY(EditAnywhere, Category="NUX|Flight", meta=(ClampMin="1.0", Units="cm/s"))
	float FlightSpeed = 1200.0f;

	UPROPERTY(EditAnywhere, Category="NUX|Flight", meta=(ClampMin="0.01", Units="s"))
	float MinFlightTime = 0.2f;

	UPROPERTY(EditAnywhere, Category="NUX|Flight", meta=(ClampMin="0.01", Units="s"))
	float MaxFlightTime = 1.0f;

	UPROPERTY(EditAnywhere, Category="NUX|Flight")
	FName TargetSocket;

	UPROPERTY(EditAnywhere, Category="NUX|Burst")
	FName BurstSocket;

	UPROPERTY(EditAnywhere, Category="NUX|Flight|Parameters")
	FName TargetLocationParameter = FName(TEXT("User.TargetLocation"));

	UPROPERTY(EditAnywhere, Category="NUX|Flight|Parameters")
	FName FlightTimeParameter = FName(TEXT("User.FlightTime"));

	UPROPERTY(EditAnywhere, Category="NUX|Flight|Parameters")
	FName AmountParameter = FName(TEXT("User.Amount"));
};
