// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Companion/TerCompanionInterestSource.h"
#include "GameFramework/Actor.h"

#include "TerPrototypeTreasure.generated.h"

class USceneComponent;
class UStaticMeshComponent;

/** Yellow prototype cube that Suget treats as a treasure-like interest source. */
UCLASS(Blueprintable, meta=(DisplayName="Ter Prototype Treasure"))
class TERGAME_API ATerPrototypeTreasure : public AActor, public ITerCompanionInterestSource
{
	GENERATED_BODY()

public:
	ATerPrototypeTreasure();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual FVector GetCompanionInterestLocation_Implementation(const ATerCompanion* Companion) const override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	TObjectPtr<UStaticMeshComponent> CubeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	TObjectPtr<USceneComponent> InterestPoint;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	FLinearColor PrototypeColor = FLinearColor(1.0f, 0.75f, 0.0f);
};
