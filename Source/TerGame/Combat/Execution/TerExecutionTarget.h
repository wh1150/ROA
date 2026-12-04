#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Templates/SubclassOf.h"
#include "UObject/Interface.h"
#include "TerExecutionTarget.generated.h"

class UAnimMontage;
class UCameraShakeBase;
class USceneComponent;
class UTerCameraMode;
class UTerGameplayAbility_Execution;
class UAnimInstance;

/** 연출 처형의 순간들. 처형 어빌리티가 자기 시계로 이 순서대로 대상에 알린다. */
UENUM(BlueprintType)
enum class ETerExecutionBeat : uint8
{
	/** 플레이어가 몸체를 타고 오른다. */
	Climb,
	/** 대상이 앞을 들어 플레이어를 떨어뜨리려 하고, 플레이어는 붙잡고 버틴다. */
	Buck,
	/** 다시 중심을 잃고 앞으로 고꾸라진다. */
	Slam,
	/** 고꾸라진 몸이 바닥에 닿는 순간. */
	SlamImpact,
	/** 플레이어가 머리 위로 옮겨 검을 마구 휘두른다. */
	Slash,
	/** 베기 한 번이 머리에 박히는 순간(여러 번 온다). */
	SlashHit,
	/** 플레이어가 백플립으로 떨어져 나온다. */
	Leap,
	/** 최종 폭발. */
	Finale,
	CallCompanion,
	RipCover,
	Hack,
	Swarm,
	DetonateRear,
	DetonateDiagonal,
	DetonateBody,
	DeflectBetty,
	HackComplete,
	LeapPrepare
};

namespace TerExecutionHack
{
	inline constexpr float HackComplete = 76.0f / 30.0f;
	inline constexpr float SwarmStart = HackComplete + 0.5f;
	inline constexpr float DeflectTimes[] = { 28.0f / 30.0f, 43.0f / 30.0f, 73.0f / 30.0f, 103.0f / 30.0f };
	inline constexpr float LeapPrepareTime = 120.0f / 30.0f;
	inline constexpr float LeapTime = 140.0f / 30.0f;
	inline constexpr double RearBlastLead = 0.3;
}

/** 큐가 함께 재생할 카메라 셰이크(대상의 가벼운/무거운 셰이크 클래스를 쓴다). */
UENUM(BlueprintType)
enum class ETerExecutionCueShake : uint8
{
	None,
	Light,
	Heavy
};

/** 처형 시계의 비트 기준으로 어느 시각에나 넣는 카메라 컷·셰이크. */
USTRUCT(BlueprintType)
struct FTerExecutionCameraCue
{
	GENERATED_BODY()

	/** 기준 비트. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cue")
	ETerExecutionBeat Beat = ETerExecutionBeat::Climb;

	/** 같은 비트가 여러 번 오면 몇 번째인지(0부터). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cue", meta=(ClampMin="0"))
	int32 Occurrence = 0;

	/** 백플립 착지(Land 섹션) 시각만큼 더 미룬다. Leap 비트와 함께 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cue")
	bool bFromLanding = false;

	/** 비트 기준 시간(게임 시간). 음수면 비트보다 먼저. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cue", meta=(Units="s"))
	float Offset = 0.0f;

	/** 이 시각에 바꿀 카메라 프로필. 비면 컷하지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cue", meta=(Categories="Ter.Camera.Profile"))
	FGameplayTag ProfileTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cue")
	ETerExecutionCueShake Shake = ETerExecutionCueShake::None;

	/** 셰이크 세기. 0이면 재생하지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cue", meta=(ClampMin="0.0"))
	float ShakeScale = 1.0f;

	/** 이 시각에 연출 카메라를 내려 평소 카메라로 돌아간다(시간·곡선은 카메라 모드의 BlendOut 설정). 이후 큐는 컷하지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cue")
	bool bReturnToPlayerCamera = false;

	/** 돌아간 평소 카메라의 피치. 요는 그 순간 연출 카메라가 보던 방향을 이어받는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cue", meta=(EditCondition="bReturnToPlayerCamera", ClampMin="-89.0", ClampMax="89.0", Units="deg"))
	float ReturnPitch = -12.0f;
};

UINTERFACE()
class TERGAME_API UTerExecutionTarget : public UInterface
{
	GENERATED_BODY()
};

/**
 * 상호작용으로 시작하는 연출 처형의 대상. 플레이어 쪽(이동·부착·몽타주·카메라·시간 배율·잠금)은
 * UTerGameplayAbility_Execution이 전부 소유하고 정리한다. 대상은 비트 알림을 받아 자기 포즈와 이펙트만 다룬다.
 */
class TERGAME_API ITerExecutionTarget
{
	GENERATED_BODY()

public:
	virtual bool CanBeExecuted(const AActor* Executor) const = 0;
	virtual TSubclassOf<UTerGameplayAbility_Execution> GetExecutionAbilityClass() const = 0;

	/** 어빌리티 활성화가 확정된 뒤 한 번 불린다. 이때부터 대상은 다른 피해와 상호작용을 받지 않는다. */
	virtual void BeginExecution(AActor* Executor) = 0;
	virtual bool UsesHackingExecution() const { return false; }
	virtual TSubclassOf<UAnimInstance> GetExecutionAnimClass() const { return nullptr; }

	/** 이 비트 동안 플레이어를 붙일 컴포넌트와 소켓, 소켓 기준 플레이어(액터) 변환. 없으면 nullptr. */
	virtual USceneComponent* GetExecutionAnchor(ETerExecutionBeat Beat, FName& OutSocket, FTransform& OutRelative) const = 0;

	virtual void NotifyExecutionBeat(ETerExecutionBeat Beat) = 0;

	/** 처형이 끝났다. bCompleted가 false면 중단이며, 대상은 스스로 정리한다(이미 사라지는 중이면 무시). */
	virtual void NotifyExecutionEnded(bool bCompleted) = 0;

	/** 비트에서 플레이어가 재생할 몽타주. Climb(오르기), Buck(붙잡고 버티기, 반복), Slash(마구 베기), Leap(백플립; Land 섹션에서 착지). */
	virtual UAnimMontage* GetExecutionMontage(ETerExecutionBeat Beat) const = 0;
	virtual TSubclassOf<UTerCameraMode> GetExecutionCameraMode() const = 0;
	virtual TSubclassOf<UCameraShakeBase> GetExecutionCameraShake(bool bHeavy) const = 0;
	/** Shake for the finale beat (the target blowing up). Defaults to the heavy shake; return null for none. */
	virtual TSubclassOf<UCameraShakeBase> GetExecutionFinaleCameraShake() const { return GetExecutionCameraShake(true); }
	/** 카메라 컷·셰이크 큐. 비어 있지 않으면 비트별 기본 카메라 전환 대신 이 큐만 쓴다. */
	virtual TArray<FTerExecutionCameraCue> GetExecutionCameraCues() const { return {}; }
};
