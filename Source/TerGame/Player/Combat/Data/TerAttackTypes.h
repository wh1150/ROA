#pragma once

#include "CoreMinimal.h"
#include "TerAttackTypes.generated.h"

class UAnimMontage;

UENUM(BlueprintType)
enum class ETerAttackInput : uint8
{
	Weak,
	Strong
};

UENUM(BlueprintType)
enum class ETerAttackType : uint8
{
	Weak01,
	Weak02,
	Strong01,
	Strong02,
	Burst_WWW,
	Burst_WWS,
	Burst_WSW,
	Burst_WSS,
	Burst_SWW,
	Burst_SWS,
	Burst_SSW,
	Burst_SSS
};

// Kept only to deserialize existing PlayerSpec attack entries.
USTRUCT(BlueprintType)
struct TERGAME_API FTerAttackData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack")
	FText Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack")
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack", meta=(ClampMin="0"))
	float DamageMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack", meta=(ClampMin="0"))
	float PoiseDamage = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Attack")
	TObjectPtr<UAnimMontage> Montage = nullptr;
};
