#pragma once

#include "CoreMinimal.h"
#include "TerAttackTraceTypes.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerAttackTraceDebugSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug")
	bool bShowTrace = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug", meta=(ClampMin="1", ClampMax="32", EditCondition="bShowTrace"))
	int32 SurfaceDetail = 1;
};
