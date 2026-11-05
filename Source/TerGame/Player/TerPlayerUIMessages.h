#pragma once

#include "Player/Combat/Data/TerAttackTypes.h"
#include "TerPlayerUIMessages.generated.h"

class APlayerController;
class APawn;
class ATerPlayerState;

// --- 카메라 기준 실제 이동/대쉬 방향. X=오른쪽, Y=전방, 이동은 속도 비율0~1이다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerHUDMotionMessage
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite)
    TObjectPtr<APawn> Pawn = nullptr;

    UPROPERTY(BlueprintReadWrite)
    FVector2D Direction = FVector2D::ZeroVector;

    UPROPERTY(BlueprintReadWrite)
    bool bDash = false;
};

// --- 실제 대쉬 소모/충전 및 최대 횟수 변경 스냅샷. Pawn으로 HUD 소유자를 구분한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerUIDashMessage
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    TObjectPtr<APawn> Pawn = nullptr;

    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    int32 Charges = 0;

    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    int32 MaxCharges = 0;

    // --- 잔여 횟수 외에도 GAS/이동/피격/콤보 제한을 포함한 실제 시전 가능 판정.
    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    bool bCanDash = false;
};

// --- HUD를 늦게 생성한 경우에도 현재 대쉬 횟수를 즉시 받는다.
USTRUCT()
struct FTerPlayerUIDashRequest
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<APlayerController> PlayerController = nullptr;
};

UENUM(BlueprintType)
enum class ETerHUDNoiseEvent : uint8
{
    Hit UMETA(DisplayName="Shielded Hit"),
    ShieldBreak,
    Death,
    UnshieldedHit
};

// --- 실제 피해/사망이 확정된 순간만 발행한다. 소유 Pawn으로 다른 플레이어의 HUD를 구분한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerHUDNoiseMessage
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadWrite, Category="Ter|UI")
    TObjectPtr<AActor> Avatar = nullptr;

    UPROPERTY(BlueprintReadWrite, Category="Ter|UI")
    ETerHUDNoiseEvent Event = ETerHUDNoiseEvent::Hit;
};

// --- GAS 체력·재생 쉴드 스냅샷. PlayerState로 수신 HUD의 소유 플레이어를 구분한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerUIHealthMessage
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    TObjectPtr<ATerPlayerState> PlayerState = nullptr;

    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    float HP = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    float MaxHP = 1.0f;

    // --- 현재 재생 쉴드. 피해와 회복 모두 같은 스냅샷에 반영한다.
    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    float RegenerativeArmor = 0.0f;

    // --- 최대 재생 쉴드. 0이면 재생 쉴드 용량이 없는 상태다.
    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    float MaxRegenerativeArmor = 0.0f;
};

UENUM(BlueprintType)
enum class ETerLowHealthStage : uint8
{
    None,
    Warning,
    Critical
};

// --- 플레이어 전투 컴포넌트가 판정한 빈사 단계. Pawn으로 수신 HUD의 소유자를 구분한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerUILowHealthMessage
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    TObjectPtr<APawn> Pawn = nullptr;

    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    ETerLowHealthStage Stage = ETerLowHealthStage::None;

    // --- Warning 임계값에서 0, HP 0에서 1. 박동 간격도 이 값을 따른다.
    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    float Severity = 0.0f;

    // --- 탈색 임계값에서 0, HP 0에서 1. 최대 탈색량은 수신 연출이 곱한다.
    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    float Desaturation = 0.0f;

    // --- HP 0 또는 사망. 저체력 연출은 사망 연출에 넘기고 즉시 정리한다.
    UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
    bool bDead = false;
};

// --- 늦게 생성된 HUD가 변경 이벤트를 기다리지 않고 현재 체력을 요청한다.
USTRUCT()
struct FTerPlayerUIHealthRequest
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<APlayerController> PlayerController = nullptr;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerUIAttackStackMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
	TArray<ETerAttackInput> Inputs;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerUIEmptyMessage
{
	GENERATED_BODY()
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerUIBurstProgressMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
	float Progress = 0.0f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerPlayerUIBurstEndedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Ter|Player|UI")
	bool bBurstExecuted = false;
};
