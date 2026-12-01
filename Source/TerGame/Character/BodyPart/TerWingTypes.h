#pragma once

#include "CoreMinimal.h"
#include "TerWingTypes.generated.h"

UENUM(BlueprintType)
enum class ETerWingMechState : uint8
{
	Folded,
	Run,
	Air,
	Dash,
	Sprint
};

UENUM(BlueprintType)
enum class ETerWingBodyState : uint8
{
	Idle,
	Transform,
	Return,
	Dash
};

UENUM(BlueprintType)
enum class ETerWingChargePhase : uint8
{
	None,
	Charging,
	Charged
};

/** 뮤리엘 날개 기본 층 목표(태그 규칙이 고른다). */
UENUM(BlueprintType)
enum class ETerWingPoseTarget : uint8
{
	Folded,
	Hover,
	Sprint
};

/** 뮤리엘 날개 기본 층 상태(목표를 향해 펴고 접는 과정까지 포함). */
UENUM(BlueprintType)
enum class ETerWingBaseState : uint8
{
	Folded,
	Opening,
	Hover,
	Sprint,
	HoldOpen,
	Closing
};
