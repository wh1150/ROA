// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameFramework/Actor.h"

#include "TerPrototypeTreasure.generated.h"

class UTerCompanionInterestComponent;
class UStaticMeshComponent;
class UTerScannableComponent;

/** Yellow prototype cube that Suget treats as a treasure-like interest source. */
UCLASS(Blueprintable, meta=(DisplayName="Ter Prototype Treasure"))
class TERGAME_API ATerPrototypeTreasure : public AActor
{
	GENERATED_BODY()

public:
	ATerPrototypeTreasure();

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	TObjectPtr<UStaticMeshComponent> CubeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	TObjectPtr<UTerCompanionInterestComponent> InterestPoint;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	TObjectPtr<UTerScannableComponent> ScannableComponent;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	FLinearColor PrototypeColor = FLinearColor(1.0f, 0.75f, 0.0f);
};
