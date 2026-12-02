#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"
#include "TerWingTypes.generated.h"

UENUM(BlueprintType)
enum class ETerWingWeaponStowMode : uint8
{
	WingMount UMETA(DisplayName="날개 거치"),
	Hidden UMETA(DisplayName="숨김"),
	Floating UMETA(DisplayName="부유")
};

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
	Closing
};

/** 날개 VFX 효과를 붙일 블레이드 위치(Wing Fx Point). */
UENUM(BlueprintType)
enum class ETerWingVfxTarget : uint8
{
	All UMETA(DisplayName="전체", ToolTip="모든 블레이드 위치"),
	LargeBlades UMETA(DisplayName="위쪽 블레이드", ToolTip="Fx Point의 '위쪽 블레이드'가 켜진 위치(뮤리엘 날개: A)"),
	SmallBlades UMETA(DisplayName="아래쪽 블레이드", ToolTip="Fx Point의 '위쪽 블레이드'가 꺼진 위치(뮤리엘 날개: B·C·D)"),
};

/**
 * 날개 VFX 이름(사용자 2026-12-02). 실제 나이아가라는 UTerWingMotionData::Vfx 표에서 연결한다.
 * Loop.* = 꺼 줄 때까지 유지(규칙 태그 기간, 구간 노티파이), Once.* = 한 번 나오고 스스로 끝남(끊지 않음).
 * 하위 태그(효과 모양 이름)는 DefaultGameplayTags.ini에서 추가한다.
 * Off = 노티파이로 쓰면 날개 VFX(Loop·Once)를 모두 끈다(Vfx 표 행 필요 없음).
 */
namespace TerWingTags
{
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VFX);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VFX_Loop);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VFX_Once);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(VFX_Off);
}
