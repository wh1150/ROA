#pragma once

#include "EditorValidatorBase.h"
#include "TerArmorWalkerValidator.generated.h"

/**
 * Checks the Blueprint side of the armor presentation contract that UTerArmorVFXProfile::IsDataValid cannot see:
 * armor entries, profile parts, tagged visual meshes, HurtBox names and dissolve materials must agree.
 */
UCLASS()
class TEREDITOR_API UTerArmorWalkerValidator : public UEditorValidatorBase
{
	GENERATED_BODY()

protected:
	virtual bool CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject,
		FDataValidationContext& InContext) const override;
	virtual EDataValidationResult ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset,
		FDataValidationContext& Context) override;
};
