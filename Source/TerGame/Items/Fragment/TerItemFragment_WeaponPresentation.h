// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Items/TerItemFragment.h"
#include "UObject/SoftObjectPtr.h"
#include "TerItemFragment_WeaponPresentation.generated.h"

class UStaticMesh;
class UTerItemDefinition;
class FDataValidationContext;

/** Static weapon visual data used by UTerWeaponPresentationComponent. */
UCLASS()
class TERGAME_API UTerItemFragment_WeaponPresentation : public UTerItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Presentation", meta=(AssetBundles="Equipped"))
	TSoftObjectPtr<UStaticMesh> PresentationMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Presentation")
	FName StowedSocketName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Presentation")
	FTransform StowedRelativeTransform;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Presentation")
	FName ActionSocketName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Weapon|Presentation")
	FTransform ActionRelativeTransform;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
