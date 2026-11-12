#include "Boss/Animation/TerGaitStateComponent.h"

UTerGaitStateComponent::UTerGaitStateComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UTerGaitStateComponent::GetLegState(int32 LegIndex, FTerGaitLegState& OutState) const
{
	if (!Legs.IsValidIndex(LegIndex)) { return false; }
	OutState = Legs[LegIndex];
	return true;
}

int32 UTerGaitStateComponent::FindLegIndex(FName FootBone) const
{
	return Legs.IndexOfByPredicate([FootBone](const FTerGaitLegState& Leg) { return Leg.FootBone == FootBone; });
}

bool UTerGaitStateComponent::IsLegPlanted(int32 LegIndex) const
{
	return Legs.IsValidIndex(LegIndex) && Legs[LegIndex].Phase == ETerGaitLegPhase::Planted;
}

void UTerGaitStateComponent::SetAttackLeg(int32 LegIndex, FVector TargetWorld)
{
	AttackLeg = LegIndex;
	AttackTarget = TargetWorld;
}

void UTerGaitStateComponent::ClearAttackLeg()
{
	AttackLeg = INDEX_NONE;
	++AttackSerial;
}

void UTerGaitStateComponent::PublishLegStates(TConstArrayView<FTerGaitLegState> NewLegs)
{
	TArray<int32, TInlineAllocator<8>> Landed;
	for (int32 Index = 0; Index < NewLegs.Num(); ++Index)
	{
		if (Legs.IsValidIndex(Index) && Legs[Index].Phase == ETerGaitLegPhase::Swinging
			&& NewLegs[Index].Phase == ETerGaitLegPhase::Planted)
		{
			Landed.Add(Index);
		}
	}
	Legs = NewLegs;
	for (const int32 Index : Landed)
	{
		OnLegPlanted.Broadcast(Index);
	}
}
