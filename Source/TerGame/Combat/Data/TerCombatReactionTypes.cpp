#include "Combat/Data/TerCombatReactionTypes.h"

#include "Combat/TerCombatGameplayTags.h"
#include "GameFramework/Actor.h"

namespace TerCombatReactionTypesPrivate
{
	TConstArrayView<FTerCombatReactionStageDefinition> GetStageDefinitions()
	{
		using namespace TerCombatGameplayTags;
		static const FTerCombatReactionStageDefinition Definitions[] =
		{
			{ Reaction_None, 0, false, false, false },
			{ Reaction_Light, 1, true, true, false },
			{ Reaction_Medium, 2, false, false, true },
			{ Reaction_Large, 3, false, false, true },
			{ Reaction_Falldown, 4, false, false, true },
		};
		return Definitions;
	}

	/** Attack-side variants: same reaction rules as their base stage, kept intact until a receiver reads them. */
	FGameplayTag FindVariantBase(const FGameplayTag Stage)
	{
		using namespace TerCombatGameplayTags;
		if (Stage == Reaction_Falldown_GuardKnockback || Stage == Reaction_Falldown_GuardKnockback_Forced) return Reaction_Falldown;
		return FGameplayTag();
	}
}

const FTerCombatReactionStageDefinition* TerCombatReactionStages::FindDefinition(const FGameplayTag Stage)
{
	for (const FTerCombatReactionStageDefinition& Definition : TerCombatReactionTypesPrivate::GetStageDefinitions())
	{
		if (Definition.Tag == Stage) 
			return &Definition;
	}
	const FGameplayTag Base = TerCombatReactionTypesPrivate::FindVariantBase(Stage);
	return Base.IsValid() ? FindDefinition(Base) : nullptr;
}

FGameplayTag TerCombatReactionStages::GetBaseStage(const FGameplayTag Stage)
{
	const FGameplayTag Base = TerCombatReactionTypesPrivate::FindVariantBase(Stage);
	return Base.IsValid() ? Base : Stage;
}

FGameplayTag TerCombatReactionStages::NormalizeAttackStage(const FGameplayTag Stage)
{
	return FindDefinition(Stage) ? Stage : TerCombatGameplayTags::Reaction_Light.GetTag();
}

FGameplayTag TerCombatReactionStages::ResolveOverride(const FGameplayTag OverrideStage, const FGameplayTag DefaultStage)
{
	return FindDefinition(OverrideStage) ? OverrideStage : DefaultStage;
}

FGameplayTag TerCombatReactionStages::GetLowerStage(const FGameplayTag Stage)
{
	const FTerCombatReactionStageDefinition* Current = FindDefinition(Stage);
	const FTerCombatReactionStageDefinition* Lower = nullptr;
	if (Current)
	{
		for (const FTerCombatReactionStageDefinition& Definition : TerCombatReactionTypesPrivate::GetStageDefinitions())
		{
			if (Definition.Order < Current->Order && (!Lower || Definition.Order > Lower->Order)) Lower = &Definition;
		}
	}
	return Lower ? Lower->Tag : FGameplayTag();
}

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
