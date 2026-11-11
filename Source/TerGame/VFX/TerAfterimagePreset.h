#pragma once

#include "Engine/DataAsset.h"
#include "VFX/TerAfterimageTypes.h"
#include "TerAfterimagePreset.generated.h"

/** Shared afterimage look for notifies and movement profiles. Character-specific meshes stay on the afterimage component. */
UCLASS(BlueprintType)
class TERGAME_API UTerAfterimagePreset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Afterimage", meta=(ShowOnlyInnerProperties))
	FTerAfterimageSettings Settings;
};
