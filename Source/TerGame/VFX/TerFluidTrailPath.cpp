#include "VFX/TerFluidTrailPath.h"
#include "VFX/TerFluidInteractionProfile.h"

bool UTerFluidTrailPath::IsValidPath() const
{
	if (!Montage || !Profile || SocketName.IsNone() || EndTime <= StartTime || Points.Num() < 2 || Points.Num() > MaxSegments + 1) { return false; }
	if (!FMath::IsNearlyZero(Points[0].Time) || !FMath::IsNearlyEqual(Points.Last().Time, EndTime - StartTime, .001f)) { return false; }
	for (int32 I = 0; I < Points.Num(); ++I)
	{
		if (Points[I].Position.ContainsNaN() || !FMath::IsFinite(Points[I].Radius) || Points[I].Radius < 1 || !FMath::IsFinite(Points[I].Time)) { return false; }
		if (I > 0 && Points[I].Time <= Points[I - 1].Time) { return false; }
	}
	return true;
}

float UTerFluidTrailPath::GetSegmentStrength(int32 SegmentIndex, float Recovery) const
{
	const int32 Count = Points.Num() - 1;
	if (SegmentIndex < 0 || SegmentIndex >= Count) { return 0; }
	const int32 Order = bRecoverFromEnd ? Count - 1 - SegmentIndex : SegmentIndex;
	const float Start = Count > 1 ? .75f * Order / (Count - 1) : 0.f;
	return 1.f - FMath::SmoothStep(Start, Start + .25f, Profile ? Profile->GetRecovery(Recovery) : Recovery);
}
