#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerArmorVFXEditorLibrary.generated.h"

class UBlueprint;

/** Editor-only cleanup used after a staged armor VFX component migration. */
UCLASS()
class TEREDITOR_API UTerArmorVFXEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Editor|Armor VFX")
	static bool RemoveLegacyArmorVFX(UBlueprint* Blueprint);

	/** Staged, project-scoped bake/migration. Dry run performs no writes; execute backs up every existing changed asset. */
	UFUNCTION(BlueprintCallable, Category="Editor|Armor VFX")
	static FString OptimizeArmoredWalkers(bool bDryRun = true);

	/** Rebakes only the Body armor fragments, split into front and back plates. Dry run performs no writes. */
	UFUNCTION(BlueprintCallable, Category="Editor|Armor VFX")
	static FString RebakeBodyDebris(bool bDryRun = true);

	/** Semantic validation of profiles, generated fragments, montage cue and actor templates. */
	UFUNCTION(BlueprintCallable, Category="Editor|Armor VFX")
	static FString ValidateArmoredWalkers();
};
