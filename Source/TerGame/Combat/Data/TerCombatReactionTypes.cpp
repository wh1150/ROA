#include "Combat/Data/TerCombatReactionTypes.h"

#include "GameFramework/Actor.h"

UAnimMontage* FTerCombatReactionMontages::Resolve(
	const AActor* Target,
	const FVector& AttackDirection) const
{
	if (!Target)
	{
		return Fallback;
	}

	const FVector DirectionToAttacker = -AttackDirection.GetSafeNormal2D();
	if (DirectionToAttacker.IsNearlyZero())
	{
		return Fallback;
	}

	const float ForwardDot = FVector::DotProduct(Target->GetActorForwardVector(), DirectionToAttacker);
	const float RightDot = FVector::DotProduct(Target->GetActorRightVector(), DirectionToAttacker);
	UAnimMontage* DirectionalMontage = nullptr;
	if (FMath::Abs(ForwardDot) >= FMath::Abs(RightDot))
	{
		DirectionalMontage = ForwardDot >= 0.0f ? Front.Get() : Back.Get();
	}
	else
	{
		DirectionalMontage = RightDot >= 0.0f ? Right.Get() : Left.Get();
	}
	return DirectionalMontage ? DirectionalMontage : Fallback.Get();
}

bool FTerCombatReactionMontages::HasAnyMontage() const
{
	return Fallback != nullptr;
}
