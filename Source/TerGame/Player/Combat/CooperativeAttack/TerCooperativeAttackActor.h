#pragma once

#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerCooperativeAttackActor.generated.h"

class ALevelSequenceActor;
class AStaticMeshActor;
class UStaticMesh;
class UTerCooperativeAttackPattern;
struct FTerCooperativeAttackHit;
struct FTerPlayerAttackStartedMessage;
struct FTerPlayerAttackTimingMessage;
struct FTerPlayerActionStateMessage;

UENUM(BlueprintType)
enum class ETerCooperativeAttackState : uint8
{
	Idle,
	Preparing,
	Attacking,
	Returning
};

UCLASS(Blueprintable)
class TERGAME_API ATerCooperativeAttackActor : public AActor
{
	GENERATED_BODY()

public:
	ATerCooperativeAttackActor();

	UFUNCTION(BlueprintCallable, Category="Cooperative Attack")
	bool PrepareAttack(UTerCooperativeAttackPattern* Pattern, bool bIgnoreCooldown = false);

	/** Immediately starts the sequence, including when preparation is incomplete. Busy attacks cannot be interrupted. */
	UFUNCTION(BlueprintCallable, Category="Cooperative Attack")
	bool RequestAttack(UTerCooperativeAttackPattern* Pattern, bool bIgnoreCooldown = false);

	UFUNCTION(BlueprintPure, Category="Cooperative Attack")
	float GetCooldownRemaining() const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooperative Attack")
	TObjectPtr<UStaticMesh> BitMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack", meta=(ClampMin="0.0", Units="s"))
	float Cooldown = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack", meta=(ClampMin="0.0", Units="s"))
	float ReturnDuration = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack")
	FVector IdleOffset = FVector(-30.0, 70.0, 60.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cooperative Attack", meta=(ClampMin="0.0", Units="cm"))
	float HoverAmplitude = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Test")
	bool bTestAllPlayerAttacks = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Test")
	bool bTestIgnoreCooldown = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cooperative Attack|Test")
	TArray<TObjectPtr<UTerCooperativeAttackPattern>> TestPatterns;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Cooperative Attack")
	ETerCooperativeAttackState State = ETerCooperativeAttackState::Idle;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool CanAcceptRequest(bool bIgnoreCooldown) const;
	FTransform GetPlayerFrame() const;
	FTransform GetAttackOrigin(const UTerCooperativeAttackPattern& Pattern) const;
	void CaptureBitTransforms();
	void BeginReturn();
	void ProcessHits(double SequenceTime);
	void ApplyHit(const FTerCooperativeAttackHit& Hit);
	void OnPlayerAttackStarted(FGameplayTag Channel, const FTerPlayerAttackStartedMessage& Message);
	void OnPlayerAttackTiming(FGameplayTag Channel, const FTerPlayerAttackTimingMessage& Message);
	void OnPlayerActionState(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message);

	UFUNCTION()
	void OnSequenceFinished();

	UPROPERTY(Transient)
	TArray<TObjectPtr<AStaticMeshActor>> Bits;

	UPROPERTY(Transient)
	TObjectPtr<ALevelSequenceActor> SequenceActor;

	UPROPERTY(Transient)
	TObjectPtr<UTerCooperativeAttackPattern> ActivePattern;

	TArray<FTransform> TransitionStarts;
	TArray<uint8> ExecutedHits;
	FGameplayMessageListenerHandle AttackStartedListener;
	FGameplayMessageListenerHandle AttackTimingListener;
	FGameplayMessageListenerHandle ActionStateListener;
	double NextAttackTime = 0.0;
	float TransitionTime = 0.0f;
	int32 NextTestPatternIndex = 0;
	bool bTestAttackPrepared = false;
};
