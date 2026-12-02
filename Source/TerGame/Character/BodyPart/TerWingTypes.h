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
	Fold UMETA(ToolTip="접힘"),
	Half UMETA(ToolTip="반쯤 편 상태(Transform 클립으로 펴서 Half 루프)"),
	Full UMETA(ToolTip="완전히 편 상태(Unfold 클립으로 펴서 Full 루프)"),
	Sprint UMETA(ToolTip="완전히 편 질주 자세(Full에서 Sprint 루프로 블렌드)")
};

/** 뮤리엘 날개 기본 층 상태(목표를 향해 펴고 접는 과정까지 포함). */
UENUM(BlueprintType)
enum class ETerWingBaseState : uint8
{
	Fold,
	Opening UMETA(ToolTip="Full로 펴는 중(Unfold)"),
	Full,
	Sprint,
	HalfOpening UMETA(ToolTip="Half로 펴는 중(Transform) 또는 Full과 크로스페이드 중"),
	Half,
	HoldOpen UMETA(ToolTip="목표가 접힘이 된 뒤 접기 전 대기(Close Delay)"),
	Closing
};
