#pragma once

#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "TerBossBalanceData.generated.h"

// 시트 열 이름과 동일한 필드. 거리 cm, 속도 cm/s, 회전 deg/s, 각도 deg.
USTRUCT(BlueprintType)
struct TERGAME_API FBossBalanceTableRow : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float MaxHealth = 1000.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float MaxPoise = 100.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float MoveSpeed = 600.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float MoveRotationSpeed = 360.0f;
	// 패턴 시트의 TrackingTurnSpeed가 -1일 때만 쓰는 기본값. 열을 생략하면 DT의 기존 값을 유지한다(새 행은 이 값).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", SheetOptional)) float AttackTurnSpeed = 180.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float TurnToTargetSpeed = 180.0f;
	// 패턴 시트의 StartFacingTolerance가 -1일 때만 쓰는 기본값. 열을 생략하면 DT의 기존 값을 유지한다(새 행은 이 값).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="180", SheetOptional)) float AttackFacingTolerance = 15.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float ApproachDistance = 650.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float RepositionDistance = 650.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="180")) float RepositionAngle = 100.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) int32 RecentHistorySize = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float RecentPatternPenalty = 0.5f;
};

// 한 행은 한 보스의 기존 ArmorEntries 항목 하나를 갱신한다.
USTRUCT(BlueprintType)
struct TERGAME_API FBossArmorBalanceTableRow : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName BossID;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FName EntryId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float MaxArmor = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1")) float MaxDamageReduction = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float DestroyedDamageMultiplier = 1.0f;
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
	// 기존 시트는 그대로 읽을 수 있다. 열을 추가하면 DA의 개별 시작 허용각도 갱신한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="-1", ClampMax="180", SheetOptional)) float StartFacingTolerance = -1.0f;
	// 등록된 Gameplay Tag 이름을 시트에 작성한다. None은 계열 태그를 비운다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(SheetOptional)) FGameplayTag CategoryTag;
	// 동일 패턴의 각 타격에 적용한다. 범위에서 누락되지 않도록 필수 열이다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float Damage = 0.0f;
	// 동일 패턴의 각 타격에 적용하는 강인도 피해다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float PoiseDamage = 0.0f;
	// Missing column preserves DA authoring; empty cell means the default Light stage.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(SheetOptional, Categories="Ter.Combat.Reaction")) FGameplayTag ReactionStage;
	// 열이 없으면 연결된 GA의 수동 설정을 보존한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="-1", SheetOptional)) float TrackingTurnSpeed = -1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="180", SheetOptional)) float TrackingMaxAngle = 60.0f;
	// 선딜 추적 구간의 루트 모션 접근(GA의 WindupApproach). 열이 없으면 GA의 수동 설정을 보존한다. 속도 0이면 접근하지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", SheetOptional)) float ChasingSpeed = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", SheetOptional)) float ChasingStopDistance = 250.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", SheetOptional)) float ChasingMaxDistance = 300.0f;
	// 접근 중 Root Motion 최대 배율(GA의 WindupApproachMaxRootScale). 1은 줄이기만 한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1", ClampMax="4", SheetOptional)) float ChasingMaxRootScale = 1.0f;
	// 타격 사이 추적 구간마다 접근을 다시 연다(GA의 bWindupApproachEveryWindow).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(SheetOptional)) bool WindupApproachEveryWindow = false;
	// 패턴 전체 강인도 피해 배율. 열을 생략하면 GA의 기존 설정을 보존한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="1", SheetOptional)) float HyperArmorMultiplier = 0.5f;

};
