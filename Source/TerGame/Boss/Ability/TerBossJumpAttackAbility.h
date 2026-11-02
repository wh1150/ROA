#pragma once

#include "Boss/Ability/TerBossAttackAbility.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TerBossJumpAttackAbility.generated.h"

class UGameplayCueNotify_Static;

// 도약 후 타겟 앞에 착지하는 Montage 공격. Montage의 Motion Warping 구간이 착지 지점으로 수평 이동을 늘리고 줄인다.
// 타겟 추적은 Boss.Event.Commit까지만 하고, Boss.Event.Flight 구간 동안 Root Motion 수직 이동을 위해 Flying으로 전환한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UBossJumpAttackAbility : public UBossAttackAbility
{
	GENERATED_BODY()

public:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	virtual void UpdateMovementSafety(float DeltaSeconds) override;

	// Montage의 Motion Warping NotifyState에 지정한 Warp Target 이름과 같아야 한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Jump")
	FName WarpTargetName = TEXT("JumpTarget");

	// 착지 시 보스 중심을 타겟보다 이만큼 앞에 둔다. 내려찍는 주먹이 보스 중심보다 앞에 닿는 거리.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Jump", meta=(ClampMin="0"))
	float LandingOffset = 200.0f;

	// 본 공격의 수직 Root Motion만 조절한다. 1은 원본, 0.5는 절반 높이이며 이동 시간은 유지한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Jump", meta=(ClampMin="0"))
	float JumpHeightScale = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Jump")
	TSubclassOf<UGameplayCueNotify_Static> LandingCueClass;

	// 수평 거리가 LandingOffset 이하면 제자리 착지(현재 위치)를 반환한다. Z는 보스 위치를 유지한다.
	UFUNCTION(BlueprintPure, Category="Boss|Jump")
	static FVector ComputeLandingLocation(const FVector& BossLocation, const FVector& TargetLocation, float Offset);

protected:
	virtual bool CanAttackFrom(const ABossBaseCharacter* Boss, const AActor* Target, const UBossPatternData* Pattern,
		const FVector& Start) const override;
	virtual bool CanTrackAttackTarget() const override;
	virtual void HandleBossEvent(const FGameplayEventData& EventData) override;

private:
	UFUNCTION()
	void OnJumpLanded(const FHitResult& Hit);
	bool bLandingCuePlayed = false;
	void UpdateWarpTarget() const;
	void LockLandingTarget();
	void SetAirborne(bool bInAirborne);
	FTransform ScaleJumpRootMotion(const FTransform& RootMotion, UCharacterMovementComponent* Movement, float DeltaSeconds);
	FOnProcessRootMotion PreviousRootMotionPostConvert;

	FTimerHandle TrackTimer;
	bool bAirborne = false;
	bool bLandingCommitted = false;
	FVector LastAirLocation = FVector::ZeroVector;
	float AirBlockedTime = 0.0f;
	int32 AirBlockedFrames = 0;
	bool FindSafeLanding(const ABossBaseCharacter* Boss, const AActor* Target, const FVector& Start, FVector& Landing) const;
};
