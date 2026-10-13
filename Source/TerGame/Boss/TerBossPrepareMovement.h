#pragma once

#include "CoreMinimal.h"
#include "TerBossPrepareMovement.generated.h"

class UAnimMontage;

UENUM(BlueprintType)
enum class EBossPrepareMove : uint8 { FrontHop, FrontLeap, BackHop, BackLeap };

USTRUCT(BlueprintType)
struct TERGAME_API FBossPrepareOption
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UAnimMontage> Montage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EBossPrepareMove Move = EBossPrepareMove::FrontHop;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0"))
	float MinTargetDistance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0"))
	float MaxTargetDistance = 1050.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0"))
	float TargetDistance = 300.0f;
};

struct TERGAME_API FBossLeapParams
{
	float Distance = 0.0f;
	float Height = 0.0f;
	float Duration = 0.0f;
	float AnimAirSpan = 0.0f;
};

namespace BossPrepareMovement
{
	TERGAME_API bool IsBackward(EBossPrepareMove Move);
	TERGAME_API FBossLeapParams FromDistance(EBossPrepareMove Move, float Distance);
	TERGAME_API FBossLeapParams ToTarget(EBossPrepareMove Move, float CurrentDistance, float TargetDistance);
}
