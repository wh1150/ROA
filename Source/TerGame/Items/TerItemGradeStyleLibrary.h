#pragma once

#include "CoreMinimal.h"
#include "Items/TerItemGrade.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerItemGradeStyleLibrary.generated.h"

UCLASS()
class TERGAME_API UTerItemGradeStyleLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category="Ter|Items|Grade", meta=(WorldContext="WorldContextObject"))
	static FText GetGradeName(const UObject* WorldContextObject, ETerItemGrade Grade);

	UFUNCTION(BlueprintPure, Category="Ter|Items|Grade", meta=(WorldContext="WorldContextObject"))
	static FLinearColor GetGradeColor(const UObject* WorldContextObject, ETerItemGrade Grade);
};
