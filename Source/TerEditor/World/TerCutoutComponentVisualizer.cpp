// Copyright Epic Games, Inc. All Rights Reserved.
#include "TerCutoutComponentVisualizer.h"

#include "Map/TerCutoutComponent.h"
#include "SceneManagement.h"

namespace
{
	/** One ellipse in the plane of AxisA/AxisB. */
	void DrawEllipse(FPrimitiveDrawInterface* PDI, const FVector& Center, const FVector& AxisA, const FVector& AxisB,
		double RadiusA, double RadiusB, const FLinearColor& Color)
	{
		constexpr int32 Segments = 32;
		FVector Prev = Center + AxisA * RadiusA;
		for (int32 Index = 1; Index <= Segments; ++Index)
		{
			const double Angle = 2.0 * UE_DOUBLE_PI * Index / Segments;
			const FVector Next = Center + AxisA * (RadiusA * FMath::Cos(Angle)) + AxisB * (RadiusB * FMath::Sin(Angle));
			PDI->DrawLine(Prev, Next, Color, SDPG_World, 1.5f);
			Prev = Next;
		}
	}
}

void FTerCutoutComponentVisualizer::DrawVisualization(const UActorComponent* Component, const FSceneView* View, FPrimitiveDrawInterface* PDI)
{
	const UTerCutoutComponent* Cutout = Cast<UTerCutoutComponent>(Component);
	if (!Cutout || !PDI)
	{
		return;
	}
	const FVector Center = Cutout->GetShapeCenter();
	const FQuat Rotation = Cutout->GetComponentQuat();
	const FVector X = Rotation.GetAxisX(), Y = Rotation.GetAxisY(), Z = Rotation.GetAxisZ();
	const FVector E = Cutout->GetScaledExtent();
	const FLinearColor Color(1.0f, 0.2f, 0.25f);

	if (Cutout->Shape == ETerCutoutShape::Box)
	{
		DrawOrientedWireBox(PDI, Center, X, Y, Z, E, Color, SDPG_World, 1.5f);
	}
	else if (Cutout->Shape == ETerCutoutShape::Mesh)
	{
		// The baked field's box; the cut follows the mesh inside it.
		DrawOrientedWireBox(PDI, Center, X, Y, Z, E, FLinearColor(1.0f, 0.55f, 0.1f), SDPG_World, 1.0f);
	}
	else
	{
		DrawEllipse(PDI, Center, X, Y, E.X, E.Y, Color);
		DrawEllipse(PDI, Center, X, Z, E.X, E.Z, Color);
		DrawEllipse(PDI, Center, Y, Z, E.Y, E.Z, Color);
	}
}
