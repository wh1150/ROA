#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerArmorVFXEditorLibrary.generated.h"

class UBlueprint;
class UNiagaraSystem;
class UAnimMontage;
class UAnimSequence;
class USkeletalMesh;
class UAnimBlueprint;

/** Editor-only cleanup used after a staged armor VFX component migration. */
UCLASS()
class TEREDITOR_API UTerArmorVFXEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Editor|MULE")
	static bool ConfigureMuleExecutionSeat(USkeletalMesh* Mesh, FTransform BoneRelative);
	UFUNCTION(BlueprintCallable, Category="Editor|MULE")
	static bool ConfigureMuleExecutionGrip(USkeletalMesh* Mesh, FTransform BoneRelative);
	/** Updates only the new hacking-performance montages; source execution assets are never changed. */
	UFUNCTION(BlueprintCallable, Category="Editor|MULE")
	static bool ConfigureMulePerformanceMontage(UAnimMontage* Montage, UAnimSequence* Animation, float LandTime = -1.0f);
	UFUNCTION(BlueprintCallable, Category="Editor|MULE")
	static FString ExportMuleExecutionFace(USkeletalMesh* Mesh);
	UFUNCTION(BlueprintCallable, Category="Editor|MULE")
	static int32 BakeMuleExecutionEyeClose(USkeletalMesh* Mesh, const TArray<FVector>& Positions);
	UFUNCTION(BlueprintCallable, Category="Editor|MULE")
	static UAnimBlueprint* CreateMuleExecutionAnimBlueprint(UAnimSequence* Animation);
	/** Configures/compiles only the dedicated MULE Steam_01 copy as a single directional discharge. */
	UFUNCTION(BlueprintCallable, Category="Editor|MULE")
	static bool ConfigureMuleSteamJet(UNiagaraSystem* System);
	/** Switches every emitter of the dedicated MULE attack-warning copy to local space so flares ride the moving head. Returns emitters changed (-1 on a wrong asset or failed compile). */
	UFUNCTION(BlueprintCallable, Category="Editor|MULE")
	static int32 ConfigureMuleAttackWarning(UNiagaraSystem* System);

	UFUNCTION(BlueprintCallable, Category="Editor|Armor VFX")
	static bool RemoveLegacyArmorVFX(UBlueprint* Blueprint);

	/** Staged, project-scoped bake/migration. Dry run performs no writes; execute backs up every existing changed asset. */
	UFUNCTION(BlueprintCallable, Category="Editor|Armor VFX")
	static FString OptimizeArmoredWalkers(bool bDryRun = true);

	/** Rebakes only the Body armor fragments, split into front and back plates. Dry run performs no writes. */
	UFUNCTION(BlueprintCallable, Category="Editor|Armor VFX")
	static FString RebakeBodyDebris(bool bDryRun = true);

	/** Preview/bake only the four hidden MULE leg subtrees using the walker fragment builder. */
	UFUNCTION(BlueprintCallable, Category="Editor|Armor VFX")
	static FString BakeMuleLegDebris(UBlueprint* Blueprint, bool bDryRun = true);
	/** Bake debris from the two explicitly partitioned review-selection material slots. */
	UFUNCTION(BlueprintCallable, Category="Ter|Armor VFX|Editor")
	static FString BakeMuleReviewedParts(UBlueprint* Blueprint, bool bDryRun = true);
	/** Bake the execution finale fragments (Head subtree, rear Lower05 subtrees) into ExecutionDebris only. */
	UFUNCTION(BlueprintCallable, Category="Ter|Armor VFX|Editor")
	static FString BakeMuleExecutionDebris(UBlueprint* Blueprint, bool bDryRun = true);

	/** Semantic validation of profiles, generated fragments, montage cue and actor templates. */
	UFUNCTION(BlueprintCallable, Category="Editor|Armor VFX")
	static FString ValidateArmoredWalkers();
};
