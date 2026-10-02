// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Engine/DataAsset.h"
#include "UObject/SoftObjectPtr.h"
#include "TerEquipmentDefinition.generated.h"

class UStaticMesh;

/** Static data describing how an equippable item behaves while equipped. */
UCLASS(BlueprintType, Const, NotBlueprintable)
class TERGAME_API UTerEquipmentDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Mesh used by the player's presentation component while this equipment is active. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Presentation", meta=(AssetBundles="Equipped"))
	TSoftObjectPtr<UStaticMesh> PresentationMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Presentation")
	FName StowedSocketName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Presentation")
	FTransform StowedRelativeTransform;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Presentation")
	FName ActionSocketName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Presentation")
	FTransform ActionRelativeTransform;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
