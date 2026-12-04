// Copyright Epic Games, Inc. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerCutoutActor.generated.h"

class UTerCutoutComponent;
class UBillboardComponent;

/**
 * Level actor for UTerCutoutComponent: place it like a decal; overlapping static meshes are cut when a move or an edit
 * finishes, and released when it is moved away or deleted.
 */
UCLASS(meta = (DisplayName = "Ter Cutout Actor"))
class TERGAME_API ATerCutoutActor : public AActor
{
	GENERATED_BODY()

public:
	ATerCutoutActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cutout")
	TObjectPtr<UTerCutoutComponent> Cutout;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UBillboardComponent> Sprite;
#endif

#if WITH_EDITOR
	virtual void PostEditMove(bool bFinished) override;
	virtual void Destroyed() override;
#endif
};
