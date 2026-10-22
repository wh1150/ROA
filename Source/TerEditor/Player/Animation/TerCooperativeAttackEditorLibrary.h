#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerCooperativeAttackEditorLibrary.generated.h"

class UBlueprint;

UCLASS()
class TEREDITOR_API UTerCooperativeAttackEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Creates four test patterns, configures BP_CooperativeAttack and assigns its class to the player. Existing patterns are preserved. */
	UFUNCTION(BlueprintCallable, Category="Ter|Cooperative Attack", meta=(DevelopmentOnly))
	static bool CreateCooperativeAttackTestAssets(UBlueprint* PlayerBlueprint, FString& OutError);
};
