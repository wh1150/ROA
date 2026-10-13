#include "Boss/TerBossPrepareMovement.h"

bool BossPrepareMovement::IsBackward(EBossPrepareMove Move)
{
	return Move == EBossPrepareMove::BackHop || Move == EBossPrepareMove::BackLeap;
}

FBossLeapParams BossPrepareMovement::FromDistance(EBossPrepareMove Move, float Distance)
{
	const bool bLeap = Move == EBossPrepareMove::FrontLeap || Move == EBossPrepareMove::BackLeap;
	const float Min = bLeap ? 700.0f : 150.0f;
	const float Max = bLeap ? 2500.0f : 750.0f;
	FBossLeapParams Params;
	Params.Distance = FMath::Clamp(Distance, Min, Max);
	const float Alpha = (Params.Distance - Min) / (Max - Min);
	Params.Duration = bLeap ? FMath::Lerp(0.7f, 1.1f, Alpha) : FMath::Lerp(0.25f, 0.5f, Alpha);
	Params.Height = bLeap ? FMath::Lerp(120.0f, 200.0f, Alpha) : FMath::Lerp(20.0f, 60.0f, Alpha);
	Params.AnimAirSpan = bLeap ? 34.0f / 30.0f : 11.0f / 30.0f;
	return Params;
}

FBossLeapParams BossPrepareMovement::ToTarget(EBossPrepareMove Move, float CurrentDistance, float TargetDistance)
{
	return FromDistance(Move, IsBackward(Move) ? TargetDistance - CurrentDistance : CurrentDistance - TargetDistance);
}
