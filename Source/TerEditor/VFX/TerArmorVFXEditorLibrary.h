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
};
