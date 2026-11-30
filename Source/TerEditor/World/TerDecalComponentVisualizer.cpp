// Copyright Epic Games, Inc. All Rights Reserved.
#include "TerDecalComponentVisualizer.h"

#include "Map/TerDecalComponent.h"
#include "SceneManagement.h"

void FTerDecalComponentVisualizer::DrawVisualization(const UActorComponent* Component, const FSceneView* View, FPrimitiveDrawInterface* PDI)
{
	const UTerDecalComponent* Decal = Cast<UTerDecalComponent>(Component);
	if (!Decal || !PDI)
	{
		return;
	}

	// The decal projects inside DecalSize (half extents) scaled by the component transform: the same box the renderer uses.
	const FTransform& Transform = Decal->GetComponentTransform();
	const FVector Extent = (Decal->DecalSize * Transform.GetScale3D()).GetAbs();
	// Green: fine. Orange: no material, or a material from the other family than Use Graffiti asks for.
	const bool bOk = Decal->GetRenderMaterial() && Decal->IsMaterialInSelectedFamily();
	const FLinearColor Color = bOk ? FLinearColor(0.0f, 1.0f, 0.45f) : FLinearColor(1.0f, 0.35f, 0.2f);

	const FVector AxisX = Transform.GetUnitAxis(EAxis::X);
	const FVector AxisY = Transform.GetUnitAxis(EAxis::Y);
	const FVector AxisZ = Transform.GetUnitAxis(EAxis::Z);
	DrawOrientedWireBox(PDI, Transform.GetLocation(), AxisX, AxisY, AxisZ, Extent, Color, SDPG_World, 1.5f);

	// Kept area after Clipping Offset. Decal UV: U runs along local Z, V along local Y (DeferredDecal.usf).
	const FTerDecalClipping& Clip = Decal->ClippingOffset;
	if (!Clip.IsZero())
	{
		const double HalfV = 1.0 - Clip.Top - Clip.Bottom;
		const double HalfU = 1.0 - Clip.Left - Clip.Right;
		if (HalfV > 0.0 && HalfU > 0.0)
		{
			const FVector Center = Transform.GetLocation()
				+ AxisY * ((Clip.Top - Clip.Bottom) * Extent.Y)
				+ AxisZ * ((Clip.Left - Clip.Right) * Extent.Z);
			DrawOrientedWireBox(PDI, Center, AxisX, AxisY, AxisZ,
				FVector(Extent.X, Extent.Y * HalfV, Extent.Z * HalfU), FLinearColor(1.0f, 0.85f, 0.1f), SDPG_World, 2.0f);
		}
	}
}
