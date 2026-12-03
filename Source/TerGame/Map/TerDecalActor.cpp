// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerDecalActor.h"

#include "Map/TerDecalComponent.h"

ATerDecalActor::ATerDecalActor(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UTerDecalComponent>(TEXT("NewDecalComponent")))
{
}

UTerDecalComponent* ATerDecalActor::GetTerDecal() const
{
	return Cast<UTerDecalComponent>(GetDecal());
}
