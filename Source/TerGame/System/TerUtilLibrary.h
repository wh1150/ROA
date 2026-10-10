#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerUtilLibrary.generated.h"

UCLASS()
class TERGAME_API UTerUtilLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** 직전 결과를 제외한 랜덤 선택. */
	UFUNCTION(BlueprintCallable, Category="Ter|Util|Random", meta=(DisplayName="Random Index Excluding Previous"))
	static int32 RandomIndexExcluding(int32 Count, int32 PreviousIndex = -1);
};
