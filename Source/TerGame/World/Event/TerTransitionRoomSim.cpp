#include "World/Event/TerTransitionRoomSim.h"

FTerTransitionRoomSim::FLimits FTerTransitionRoomSim::MakeLimits(double RoomHalfCells, double OpenCells, double FarCells)
{
	FLimits Limits;
	Limits.RoomHalf = FMath::Clamp(static_cast<double>(FMath::RoundToInt(RoomHalfCells)), 1.0, 4.0);
	Limits.OpenEff = FMath::Min(OpenCells, Limits.RoomHalf - 0.5);
	Limits.FarEff = FMath::Min(FMath::Max(FarCells, Limits.OpenEff + 1.0), Limits.RoomHalf + 0.5);
	return Limits;
}

void FTerTransitionRoomSim::Reset(double RoomHalf)
{
	for (int32 Side = 0; Side < 4; ++Side)
	{
		FSide& S = Sides[Side];
		S.Line = SideSign(Side) * RoomHalf;
		S.StepStart = -1.0;
		S.StepDir = 1.0;
		S.StepSize = 1.0;
		S.StepAlong = 0.0;
	}
}

double FTerTransitionRoomSim::Distance(int32 Side, const FVector2D& ScrollCells) const
{
	const double Axis = Side < 2 ? ScrollCells.X : ScrollCells.Y;
	return SideSign(Side) * (Sides[Side].Line - Axis);
}

FTerTransitionRoomSim::FStepStarts FTerTransitionRoomSim::Update(double Now, double StepDuration, const FVector2D& ScrollCells, const FLimits& Limits)
{
	FStepStarts Starts;
	for (int32 Side = 0; Side < 4; ++Side)
	{
		FSide& S = Sides[Side];
		const double Sign = SideSign(Side);
		const double Axis = Side < 2 ? ScrollCells.X : ScrollCells.Y;
		const double Along = Side < 2 ? ScrollCells.Y : ScrollCells.X;

		// Finish: an outward step commits its line move when the opening animation ends.
		if (S.StepStart >= 0.0 && Now >= S.StepStart + StepDuration)
		{
			if (S.StepDir > 0.0)
			{
				S.Line += Sign * S.StepSize;
			}
			S.StepStart = -1.0;
		}

		// Safety snap keeps the wall window inside the tile grid.
		double D = Distance(Side, ScrollCells);
		if (D < 0.3 || D > Limits.RoomHalf + 1.5)
		{
			S.Line = static_cast<double>(FMath::RoundToInt(Axis + Sign * Limits.RoomHalf));
			S.StepStart = -1.0;
		}

		if (S.StepStart >= 0.0)
		{
			continue;
		}
		D = Distance(Side, ScrollCells);
		if (D < Limits.OpenEff)
		{
			S.StepSize = D < Limits.RoomHalf - 1.5 ? 2.0 : 1.0;
			S.StepDir = 1.0;
			S.StepAlong = Along;
			S.StepStart = Now;
			Starts.bOpen = true;
		}
		else if (D > Limits.FarEff)
		{
			S.StepSize = D > Limits.RoomHalf + 1.0 ? 2.0 : 1.0;
			S.Line -= Sign * S.StepSize;
			S.StepDir = -1.0;
			S.StepAlong = Along;
			S.StepStart = Now;
			Starts.bFollow = true;
		}
	}
	return Starts;
}
