// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"

/**
 * Registers MeshBlend actions under Tools -> Ter -> MeshBlend and the Level Editor PlayToolBar.
 */
class TEREDITOR_API FTerMeshBlendEditorMenu
{
public:
	static void RegisterMenus();
	static void UnregisterMenus();
};
