// Copyright Epic Games, Inc. All Rights Reserved.
#include "Map/TerCutoutActor.h"

#include "Components/BillboardComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Map/TerCutoutComponent.h"
#include "UObject/ConstructorHelpers.h"

ATerCutoutActor::ATerCutoutActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Cutout = CreateDefaultSubobject<UTerCutoutComponent>(TEXT("Cutout"));
	RootComponent = Cutout;

#if WITH_EDITORONLY_DATA
	Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (Sprite)
	{
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> Icon(TEXT("/Engine/EditorResources/S_DecalActorIcon"));
		Sprite->Sprite = Icon.Get();
		Sprite->SetRelativeScale3D(FVector(0.5));
		Sprite->bIsScreenSizeScaled = true;
		Sprite->SetupAttachment(Cutout);
	}
#endif
}

#if WITH_EDITOR
void ATerCutoutActor::PostEditMove(bool bFinished)
{
	Super::PostEditMove(bFinished);
	// Searching the level on every drag tick is too slow; apply once the move ends.
	if (bFinished && Cutout)
	{
		Cutout->ApplyCutout();
	}
}

void ATerCutoutActor::Destroyed()
{
	// Deleting the actor in the editor gives the meshes their original look back.
	const UWorld* World = GetWorld();
	if (Cutout && World && !World->IsGameWorld() && !IsRunningCommandlet() && !GIsReinstancing)
	{
		Cutout->ClearCutout();
	}
	Super::Destroyed();
}
#endif
