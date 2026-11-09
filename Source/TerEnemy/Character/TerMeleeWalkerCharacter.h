#pragma once

#include "CoreMinimal.h"
#include "TerWalkerCharacter.h"
#include "TerMeleeWalkerCharacter.generated.h"

class ATerMeleeWalkerAIController;
class UAIAttackTraceComponent;
class UTerWeaponAirTrailComponent;

UCLASS()
class TERENEMY_API ATerMeleeWalkerCharacter : public ATerWalkerCharacter
{
	GENERATED_BODY()

public:
	ATerMeleeWalkerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnSquadEngaged(ATerCharacter* Player) override;
	virtual bool IsAttackActive() const override;
	virtual void CancelCombatAbilities() override;
	virtual bool StartAttack() override;

	ATerMeleeWalkerAIController* GetMeleeAIController() const;
	bool TryCalculateAttackStartDistance(float& OutDistance);
	bool SetAttackWarpTarget();
	bool StartCharge();
	bool IsStrongAttackActive() const;
	virtual bool SelectAttackMontage();
	void HandleAttackComboLink();

	UPROPERTY(EditAnywhere, Category="Combat")
	float NeedChaseDistance = 700.f;

	UPROPERTY(EditAnywhere, Category="Combat")
	float MaxChaseDistance = 2000.f;

	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Aggressiveness = 0.5f;

	UPROPERTY()
	TObjectPtr<UAnimMontage> ReservedAttackMontage;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat|VFX")
	TObjectPtr<UTerWeaponAirTrailComponent> WeaponAirTrail;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UAIAttackTraceComponent> AttackTrace;

protected:
	virtual void InitAbilitySystemComponent() override;

	UPROPERTY(EditDefaultsOnly, Category="Combat", meta=(Units="cm"))
	float AttackDistanceAdjustment = 80.f;

	UPROPERTY(EditDefaultsOnly, Category="Combat", meta=(Units="cm"))
	float WeaponLength = 140.f;

	int32 WeakAttackMontageCount = 0;
	int32 StrongAttackMontageCount = 0;
	int32 WeakAttackRemaining = -1;
	int32 WeakAttackBagCursor = 0;
	int32 StrongAttackBagCursor = 0;

	FRandomStream AttackRandomStream;
	TArray<int32> WeakAttackShuffleBag;
	TArray<int32> StrongAttackShuffleBag;

	void RefillAttackBag(TArray<int32>& AttackBag, int32 MontageCount);

private:
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	int32 MaxAttackComboCount = 4;
	int32 CurrentAttackComboCount = 0;
	float AttackContactDepth = 20.f;
	float MaintainDistanceToPlayer = 0.f;
};
