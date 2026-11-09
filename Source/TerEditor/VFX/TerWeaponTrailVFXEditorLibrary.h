#pragma once
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerWeaponTrailVFXEditorLibrary.generated.h"

class UNiagaraSystem;

/**
 * Editor-only authoring for ribbons fed by UTerWeaponTrailComponent's blade sample arrays.
 * Converts a socket-following ribbon emitter (SpawnPerUnit) so it spawns one particle per sample instead:
 * adds the User arrays, disables SpawnPerUnit, adds SpawnPerFrame (count = sample count) and a
 * Particle Spawn "Set Parameters" that places each particle at its sample and pre-ages it.
 */
UCLASS()
class TEREDITOR_API UTerWeaponTrailVFXEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/** Returns false and explains in OutReport when any step fails; the system is left marked dirty, not saved. */
	UFUNCTION(BlueprintCallable, Category="VFX|Editor")
	static bool ConvertRibbonToBladeSamples(UNiagaraSystem* System, FString EmitterName, FString& OutReport);

	/**
	 * Per-sample ribbon orientation: adds User.BladeSideSamples, sets Particles.RibbonFacing from it and switches the
	 * emitter's ribbon renderers to CustomSideVector. Called by ConvertRibbonToBladeSamples; also usable on emitters
	 * converted before it existed.
	 */
	UFUNCTION(BlueprintCallable, Category="VFX|Editor")
	static bool AddBladeSideFacing(UNiagaraSystem* System, FString EmitterName, FString& OutReport);
};
