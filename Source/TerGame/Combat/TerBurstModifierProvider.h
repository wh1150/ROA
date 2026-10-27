#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TerBurstModifierProvider.generated.h"

class AActor;

/** Numeric contribution or execution snapshot. No item or provider lifetime is retained. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerBurstModifiers
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Combat|Burst")
	float DamageMultiplier = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category="Combat|Burst")
	float PoiseDamageMultiplier = 1.0f;

	bool IsValid() const;
	/** Rejects invalid/overflowing contributions without changing the accumulated result. */
	bool Accumulate(const FTerBurstModifiers& Contribution);
};

UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint))
class UTerBurstModifierProvider : public UInterface
{
	GENERATED_BODY()
};

/** OwnerActor component capability. A provider returns only its own contribution, without mutation or loading. */
class TERGAME_API ITerBurstModifierProvider
{
	GENERATED_BODY()

public:
	virtual FTerBurstModifiers GetBurstModifiers(int32 BurstNumber) const = 0;
};

namespace TerBurstModifiers
{
	/** Queries each provider component once; absent/invalid numbers return identity. Never call from a provider. */
	TERGAME_API FTerBurstModifiers Query(const AActor* OwnerActor, int32 BurstNumber);
}
