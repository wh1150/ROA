#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerSlumBlueprintLibrary.generated.h"

/** Converts the numbered OldCity source folders and configures their corridor PCG catalogs. */
UCLASS()
class TEREDITOR_API UTerSlumBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category = "Ter|Slum Authoring")
	static FString BuildSlumHouses(bool bDryRun = true);

	UFUNCTION(BlueprintCallable, Category = "Ter|Slum Authoring")
	static FString ConfigureCorridorGraphs(bool bDryRun = true);

	UFUNCTION(BlueprintCallable, Category = "Ter|Slum Authoring")
	static FString ValidateSlumHouses();

	UFUNCTION(BlueprintCallable, Category = "Ter|Slum Authoring")
	static FString TestCorridorPlacement();
};
