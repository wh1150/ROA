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
