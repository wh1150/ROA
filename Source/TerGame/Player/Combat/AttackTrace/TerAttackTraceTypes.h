#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerAttackTraceTypes.generated.h"

class UAnimNotifyState;
class UTerAttackTraceData;

struct FTerAttackTraceRequest
{
	UTerAttackTraceData* TraceData = nullptr;
	UAnimNotifyState* Source = nullptr;
	FVector BaseOffset = FVector::ZeroVector;
	FVector TipOffset = FVector::ZeroVector;
	float DamageMultiplier = 1.0f;
	float PoiseMultiplier = 1.0f;
	FGameplayTag ReactionStageOverride;
	ETerHitStopOverride HitStopOverride = ETerHitStopOverride::UseAttack;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerAttackTraceDebugSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug")
	bool bShowTrace = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debug", meta=(ClampMin="1", ClampMax="32", EditCondition="bShowTrace"))
	int32 SurfaceDetail = 1;
};
