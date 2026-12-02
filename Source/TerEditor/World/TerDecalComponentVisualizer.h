// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "ComponentVisualizer.h"

/**
 * Draws the projection box of a UTerDecalComponent from its own transform and Decal Size,
 * so the box always matches what the decal covers.
 * Drawn for every Ter Decal in a Blueprint editor viewport and for the selected actors in a level.
 */
class FTerDecalComponentVisualizer : public FComponentVisualizer
{
public:
	virtual void DrawVisualization(const UActorComponent* Component, const FSceneView* View, FPrimitiveDrawInterface* PDI) override;
};
