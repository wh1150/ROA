#pragma once
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerDamageVFXEditorLibrary.generated.h"

class UNiagaraSystem;

/** Editor-only authoring bridge for damage-effect User float controls. */
UCLASS()
class TEREDITOR_API UTerDamageVFXEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="VFX|Editor")
	static bool BindDamageVFXFloat(UNiagaraSystem* System, int32 EmitterIndex, FString ModuleName,
		FName InputName, FName UserParameter, float DefaultValue);
};
