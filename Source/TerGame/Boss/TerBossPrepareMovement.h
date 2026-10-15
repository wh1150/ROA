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

// CDO에 런타임 상태를 쓰지 않는다. 예약한 보스와 실행 Ability가 각자 검증한 계획을 보관한다.
struct TERGAME_API FBossMovementPlan
{
	int32 PrepareOptionIndex = INDEX_NONE;
	bool bIndependentLeap = false;
	bool bLegacyPreparation = false;
	FVector Start = FVector::ZeroVector;
	FVector Landing = FVector::ZeroVector;
	FVector Direction = FVector::ZeroVector;
	FBossLeapParams Leap;
};

namespace BossPrepareMovement
{
	TERGAME_API bool IsBackward(EBossPrepareMove Move);
	TERGAME_API FBossLeapParams FromDistance(EBossPrepareMove Move, float Distance);
	TERGAME_API FBossLeapParams ToTarget(EBossPrepareMove Move, float CurrentDistance, float TargetDistance);
}
