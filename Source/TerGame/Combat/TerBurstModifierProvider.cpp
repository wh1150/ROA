#include "Combat/TerBurstModifierProvider.h"

#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "TerLogChannels.h"

bool FTerBurstModifiers::IsValid() const
{
	return FMath::IsFinite(DamageMultiplier) && DamageMultiplier >= 0.0f &&
		FMath::IsFinite(PoiseDamageMultiplier) && PoiseDamageMultiplier >= 0.0f;
}

bool FTerBurstModifiers::Accumulate(const FTerBurstModifiers& Contribution)
{
	FTerBurstModifiers Product;
	Product.DamageMultiplier = DamageMultiplier * Contribution.DamageMultiplier;
	Product.PoiseDamageMultiplier = PoiseDamageMultiplier * Contribution.PoiseDamageMultiplier;
	if (!Contribution.IsValid() || !Product.IsValid()) return false;
	*this = Product;
	return true;
}

FTerBurstModifiers TerBurstModifiers::Query(const AActor* OwnerActor, const int32 BurstNumber)
{
	FTerBurstModifiers Result;
	if (!IsValid(OwnerActor) || BurstNumber < 1 || BurstNumber > 4) return Result;
	TInlineComponentArray<UActorComponent*> Components;
	OwnerActor->GetComponents(Components);
	for (const UActorComponent* Component : Components)
	{
		if (!IsValid(Component)) continue;
		const auto* Provider = Cast<ITerBurstModifierProvider>(Component);
		if (Provider && !Result.Accumulate(Provider->GetBurstModifiers(BurstNumber)))
		{
			UE_LOG(LogTer, Warning, TEXT("Burst %d: invalid modifier contribution from '%s'; skipped."),
				BurstNumber, *GetNameSafe(Component));
		}
	}
	return Result;
}
