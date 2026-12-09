#pragma once

#include "CoreMinimal.h"

/**
 * Wall-line state for the area-transition room (treadmill room).
 * Side 0 = +X wall, 1 = -X wall, 2 = +Y wall, 3 = -Y wall. Lines are in cells (CellSize cm).
 * A step moves a wall outward (Dir +1, after the inner layer opened) or inward (Dir -1, immediately) by Size cells.
 */
struct TERGAME_API FTerTransitionRoomSim
{
	struct FSide
	{
		double Line = 0.0;
		double StepStart = -1.0;
		double StepDir = 1.0;
		double StepSize = 1.0;
		double StepAlong = 0.0;
	};

	FSide Sides[4];

	/** Inputs per update; RoomHalf/OpenEff/FarEff come from FTerTransitionRoomSim::MakeLimits. */
	struct FLimits
	{
		double RoomHalf = 3.0;
		double OpenEff = 2.5;
		double FarEff = 3.5;
	};

	/** Wall steps that began during one Update, by direction. */
	struct FStepStarts
	{
		bool bOpen = false;
		bool bFollow = false;
	};

	static FLimits MakeLimits(double RoomHalfCells, double OpenCells, double FarCells);

	static double SideSign(int32 Side) { return (Side == 0 || Side == 2) ? 1.0 : -1.0; }

	void Reset(double RoomHalf);

	/** ScrollCells = accumulated player travel / CellSize. Order per side: finish step, safety snap, start step. */
	FStepStarts Update(double Now, double StepDuration, const FVector2D& ScrollCells, const FLimits& Limits);

	/** Distance in cells from the player to the wall line (positive = wall in front). */
	double Distance(int32 Side, const FVector2D& ScrollCells) const;
};
