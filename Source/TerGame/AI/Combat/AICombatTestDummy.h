#pragma once

#include "GameFramework/Actor.h"
#include "Engine/HitResult.h"
#include "AbilitySystemInterface.h"
#include "AbilitySystemComponent.h"
#include "Combat/Damage/TerDamageable.h"
#include "AICombatTestDummy.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class UAIAttackTraceComponent;
class UAbilitySystemComponent;

// Observes boss CombatHit delivery; only this debug actor calculates its own test HP.
UCLASS(Blueprintable)
class TERGAME_API AAICombatTestDummy : public AActor, public IAbilitySystemInterface, public ITerDamageable
{
	GENERATED_BODY()

public:
	AAICombatTestDummy();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override { return AbilitySystem; }
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat Test")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat Test")
	TObjectPtr<UBoxComponent> HitBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat Test")
	TObjectPtr<UStaticMeshComponent> Cube;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat Test")
	TObjectPtr<UTextRenderComponent> StatusText;

	// Assign the boss to observe. If empty, BeginPlay binds only when exactly one AI trace owner exists.
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Combat Test")
	TObjectPtr<AActor> TraceSource;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat Test", meta=(ClampMin="1"))
	float MaxHealth = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat Test")
	bool bPerfectGuardTestMode = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Combat Test")
	float Health = 100.0f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Combat Test")
	int32 DamageHitCount = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Combat Test")
	int32 PerfectGuardCount = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Combat Test")
	FName LastHitId;

	UFUNCTION(BlueprintCallable, Category="Combat Test")
	bool SetTraceSource(AActor* InSource);

	UFUNCTION(BlueprintCallable, CallInEditor, Category="Combat Test")
	void ResetTest();

	// PIE only: use this cube as the selected boss's target through its normal AI flow.
	UFUNCTION(BlueprintCallable, CallInEditor, Category="Combat Test")
	void StartBossTest();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void ReceiveTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded);
	void ReportTraceHit(FName HitId, bool bCanBeGuarded, float PreviousHealth, FString Pattern);
	void ReceiveDamageEffect(UAbilitySystemComponent* Source, const FGameplayEffectSpec& Spec, FActiveGameplayEffectHandle Handle);
	void UpdateStatusText();
	TWeakObjectPtr<UAIAttackTraceComponent> BoundTrace;
	FTimerHandle FeedbackTimer;
};
