#pragma once

#include "Engine/DataTable.h"
#include "BossBalanceData.generated.h"

// 시트 열 이름과 동일한 필드. 거리 cm, 속도 cm/s, 회전 deg/s, 각도 deg.
USTRUCT(BlueprintType)
struct TERGAME_API FBossBalanceTableRow : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float MaxHealth = 1000.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float MaxPoise = 100.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float MoveSpeed = 600.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float MoveRotationSpeed = 360.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float AttackTurnSpeed = 180.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float TurnToTargetSpeed = 180.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="180")) float AttackFacingTolerance = 15.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float ApproachDistance = 650.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float RepositionDistance = 650.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="180")) float RepositionAngle = 100.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) int32 RecentHistorySize = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float RecentPatternPenalty = 0.5f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FBossPatternBalanceTableRow : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float BaseUtility = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float DistanceUtility = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float IdealMinDistance = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float IdealMaxDistance = 300.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float DistanceFalloff = 500.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) bool UseHardRange = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float HardMinDistance = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float HardMaxDistance = 1500.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float CooldownTime = 0.0f;
};
