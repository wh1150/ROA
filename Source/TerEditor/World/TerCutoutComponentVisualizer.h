// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "ComponentVisualizer.h"

/** Draws a UTerCutoutComponent's shape (box or ellipsoid) in the editor viewport. */
class FTerCutoutComponentVisualizer : public FComponentVisualizer
{
public:
	virtual void DrawVisualization(const UActorComponent* Component, const FSceneView* View, FPrimitiveDrawInterface* PDI) override;
};
