// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Items/TerItemFragment.h"
#include "UObject/SoftObjectPtr.h"
#include "TerItemFragment_Pickup.generated.h"

class FDataValidationContext;
class UAnimMontage;
class UNiagaraSystem;
class UStaticMesh;
class UTerItemDefinition;

UENUM(BlueprintType)
enum class ETerPickupMontagePolicy : uint8
{
	UseCommon,
	Override,
	None
};

/** World presentation and optional player motion override for an item pickup. */
UCLASS()
class TERGAME_API UTerItemFragment_Pickup : public UTerItemFragment
{
	GENERATED_BODY()

public:
	virtual void GetProvidedActions(FGameplayTagContainer& OutActions) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pickup", meta=(AssetBundles="Pickup"))
	TSoftObjectPtr<UStaticMesh> WorldMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pickup")
	FVector WorldScale = FVector::OneVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pickup")
	TObjectPtr<UNiagaraSystem> NiagaraSystem;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pickup|Animation")
	ETerPickupMontagePolicy MontagePolicy = ETerPickupMontagePolicy::UseCommon;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Pickup|Animation", meta=(EditCondition="MontagePolicy == ETerPickupMontagePolicy::Override", EditConditionHides))
	TObjectPtr<UAnimMontage> MontageOverride;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
