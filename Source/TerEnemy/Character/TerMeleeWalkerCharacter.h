#pragma once

#include "CoreMinimal.h"
#include "TerWalkerCharacter.h"
#include "TerMeleeWalkerCharacter.generated.h"

class UTerMeleeEnemyMontageData;
class ATerMeleeWalkerAIController;
class UAIAttackTraceComponent;
class UTerWeaponAirTrailComponent;
class UTerMeleeSquadSubsystem;
class UStaticMeshComponent;

UCLASS()
class TERENEMY_API ATerMeleeWalkerCharacter : public ATerWalkerCharacter
{
	GENERATED_BODY()

public:
	ATerMeleeWalkerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual bool OnSquadJoined(ATerCharacter* Player) override;
	virtual bool IsAttackActive() const override;
	virtual void CancelCombatAbilities() override;
	virtual bool ShouldDeferEngageLeash() const override;
	virtual bool StartAttack() override;
	virtual void SetCombatAnimUpdate(bool bInCombat) override;

	UTerMeleeSquadSubsystem* GetMeleeSquadSubsystem();
	bool StartDraw();
	bool IsDrawMontageRunning() const;
	bool IsWeaponSheathed() const;
	bool StartSheathe();
	virtual bool CanDodge() const override;
	virtual float GetPlayerLoseDistance() const override { return MaxChaseDistance; }

	/* 칼을 손 소켓 또는 검집 소켓에 붙인다. 납도 중에는 블렌드와 무관하게 칼이 검집에 고정된다. */
	void AttachSwordToHand(bool bToHand);
	/* bDrawn 에 맞춰 칼 부착 위치를 맞춘다. */
	void SyncSwordAttachment() { AttachSwordToHand(bDrawn); }
	
	ATerMeleeWalkerAIController* GetMeleeAIController() const;
	bool TryCalculateAttackStartDistance(float& OutDistance);
	bool SetAttackWarpTarget();
	bool StartCharge();
	bool IsStrongAttackActive() const;
	virtual bool SelectAttackMontage();
	void HandleAttackComboLink();
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	bool bDrawn = false;
	
	UPROPERTY(BlueprintReadOnly, Category="Combat")
	bool bCombatPose = false;

	UPROPERTY(EditAnywhere, Category="Combat")
	float NeedChaseDistance = 700.f;

	UPROPERTY(EditAnywhere, Category="Combat")
	float MaxChaseDistance = 15000.f;

	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Aggressiveness = 0.7f;

	UPROPERTY()
	TObjectPtr<UAnimMontage> ReservedAttackMontage;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat|VFX")
	TObjectPtr<UTerWeaponAirTrailComponent> WeaponAirTrail;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UAIAttackTraceComponent> AttackTrace;

	int32 CurrentAttackComboCount = 0;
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
	TObjectPtr<UTerMeleeEnemyMontageData> MontageData;
	
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	int32 MaxAttackComboCount = 4;

	/* 발도 상태에서 칼이 붙는 메시 소켓. 이 소켓에 붙은 스태틱 메시를 칼로 본다. */
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	FName SwordHandSocketName = TEXT("Socket_Sword");

	/* 납도 상태에서 칼이 붙는 메시 소켓(검집 메시와 같은 소켓). */
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	FName SwordSheathSocketName = TEXT("Socket_SwordSheath");

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> SwordMesh;

	/* Sword walker의 발검, 납도에 사용 */
	void OnDrawMontageBlendedIn(UAnimMontage* Montage);
	void OnDrawMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	void OnDrawMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void OnSheatheMontageBlendedIn(UAnimMontage* Montage);
	void OnSheatheMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	
	float AttackContactDepth = 20.f;
	float MaintainDistanceToPlayer = 0.f;
	TWeakObjectPtr<UTerMeleeSquadSubsystem> CachedMeleeSquadSubsystem;
};
