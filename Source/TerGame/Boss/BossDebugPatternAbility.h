#pragma once

#include "AbilitySystem/TerGameplayAbility.h"
#include "TimerManager.h"
#include "BossDebugPatternAbility.generated.h"

UENUM(BlueprintType)
enum class EBossDebugMovement : uint8 { None, Sprint, Reposition };

// 애니메이션/대미지 없이 기존 DA → GAS → StateTree 완료 흐름을 확인한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UBossDebugPatternAbility : public UTerGameplayAbility
{
	GENERATED_BODY()
public:
	UBossDebugPatternAbility();
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	virtual bool CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Debug")
	FName DebugPatternName;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Debug")
	EBossDebugMovement MovementType = EBossDebugMovement::None;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Debug", meta=(ClampMin="0"))
	float WindupTime = 0.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Debug", meta=(ClampMin="0.02"))
	float ActionTime = 0.6f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Debug", meta=(ClampMin="0"))
	float RecoveryTime = 0.8f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Debug", meta=(ClampMin="0"))
	float CooldownTime = 4.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|Debug", meta=(ClampMin="0"))
	float TravelDistance = 1200.0f;

private:
	void TickPattern();
	void PrintPhase(const TCHAR* Phase) const;
	FTimerHandle TickHandle;
	double StartedAt = 0.0;
	double PreviousTickAt = 0.0;
	double NextAllowedAt = 0.0;
	FVector TravelDirection = FVector::ZeroVector;
	float RemainingTravel = 0.0f;
	float TravelSpeed = 0.0f;
	int32 PhaseIndex = 0;
	bool bPolicySaved = false;
	bool bPreviousOrientToMovement = false;
	bool bPreviousControllerDesiredRotation = false;
	bool bPreviousControllerYaw = false;
};

UCLASS(Blueprintable)
class TERGAME_API UBossDebugMeleeAbility : public UBossDebugPatternAbility
{
	GENERATED_BODY()
public:
	UBossDebugMeleeAbility();
};
UCLASS(Blueprintable)
class TERGAME_API UBossDebugHeavyAbility : public UBossDebugPatternAbility
{
	GENERATED_BODY()
public:
	UBossDebugHeavyAbility();
};
UCLASS(Blueprintable)
class TERGAME_API UBossDebugSprintAbility : public UBossDebugPatternAbility
{
	GENERATED_BODY()
public:
	UBossDebugSprintAbility();
};
UCLASS(Blueprintable)
class TERGAME_API UBossDebugShockwaveAbility : public UBossDebugPatternAbility
{
	GENERATED_BODY()
public:
	UBossDebugShockwaveAbility();
};
UCLASS(Blueprintable)
class TERGAME_API UBossDebugRepositionAbility : public UBossDebugPatternAbility
{
	GENERATED_BODY()
public:
	UBossDebugRepositionAbility();
};
