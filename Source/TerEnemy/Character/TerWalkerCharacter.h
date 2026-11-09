#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "ModularCharacter.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Player/Component/TerLockOnTarget.h"
#include "UI/TargetInfo/TerTargetInfoProvider.h"
#include "AI/Perception/TerSightHeightPolicy.h"
#include "TerWalkerCharacter.generated.h"

class UTerSoundCatalogComponent;
class UTerWeaponAirTrailComponent;
class ATerCharacter;
class UTerAbilitySet;
class UTerEnemyCombatComponent;
class UTerPoiseComponent;
class UTerDamageReceiverComponent;
class UTerHitVFXComponent;
class UAIAttackTraceComponent;
class UTerEnemyAttributeSet;
class UTerAbilitySystemComponent;
class ATerWalkerAIController;
class UMotionWarpingComponent;
class UTerEnemyMontageData;
class UAIHurtboxComponent;

UCLASS()
class TERENEMY_API ATerWalkerCharacter : public AModularCharacter, public IAbilitySystemInterface, public ITerDamageable, public ITerLockOnTarget, public ITerTargetInfoProvider, public ITerSightHeightPolicy
{
	GENERATED_BODY()

public:
	ATerWalkerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="AI|Combat", meta=(Categories="Ter.Character.Type.Enemy"))
	FGameplayTag TargetRankTag;

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	virtual void BeginPlay() override;
	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	virtual FVector GetDefaultLockOnPivotLocation() const override;
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const override;
	virtual UTerTargetInfoViewModel* CreateTargetInfoViewModel(UObject* Outer) override;
	virtual bool IsTargetWithinSightHeight(const ACharacter* Target) const override;
	
	// 스쿼드에서 적 발견 시
	void OnSquadEngaged(ATerCharacter* Player);
	
	bool TryCalculateAttackStartDistance(float& OutDistance);
	bool SetAttackWarpTarget();
	
	bool StartDraw();
	bool StartAttack();
	bool StartTurn(const float TargetYaw);
	bool StartDodge();
	bool StartSheathe();
	bool StartCharge();
	bool IsStrongAttackActive() const;
	bool UpdateTurnToYaw(float DeltaTime);
	void DropWeapon();
	void EnableDeathRagdoll();
	
	virtual bool SelectAttackMontage();
	
	void HandleAttackComboLink();

	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	bool bDrawn = false;
	
	bool bTurnMontageEnded = false;
	bool bTurnMontageInterrupted = false; 
	bool bPlayerDead = false;
	
	float DefaultWalkSpeed = 700.f;
	float StrafeWalkSpeed = 200.f;
	FVector HomeLocation = FVector::ZeroVector;
	FRotator HomeRotation = FRotator::ZeroRotator;
	
	UPROPERTY()
	TObjectPtr<ATerCharacter> TargetPlayer;
	
	UPROPERTY()
	TObjectPtr<ATerWalkerAIController> AIController;
	
	UPROPERTY(BlueprintReadOnly, Category="Combat")
	bool bCombatPose = false;
	
	UPROPERTY(EditAnywhere, Category="Combat")
	float NeedChaseDistance = 700.f;
	
	UPROPERTY(EditAnywhere, Category="Combat")
	float MaxChaseDistance = 2000.f;
	
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Aggressiveness = 0.5f;
	
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AvoidanceProbability = 0.2f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float MinAvoidanceDistance = 300.f;
	
	UPROPERTY()
	TObjectPtr<UAnimMontage> ReservedAttackMontage;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|Combat")
	TObjectPtr<UAIHurtboxComponent> Hurtbox;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UMotionWarpingComponent> MotionWarpingComponent;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat|VFX")
	TObjectPtr<UTerWeaponAirTrailComponent> WeaponAirTrail;

	/** Walker의 공격 명중 VFX 프로필을 설정하는 컴포넌트입니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat|VFX")
	TObjectPtr<UTerHitVFXComponent> AttackHitVFX;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sound")
	TObjectPtr<UTerSoundCatalogComponent> SoundCatalogComponent;
	
	// --------- GAS 및 전투 관련 ---------
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
	TObjectPtr<UTerAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
	TObjectPtr<UTerEnemyAttributeSet> AttributeSet;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UAIAttackTraceComponent> AttackTrace;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UTerDamageReceiverComponent> DamageReceiverComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UTerEnemyCombatComponent> CombatComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UTerPoiseComponent> PoiseComponent;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="1"))
	float InitialHealth = 1000.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="1"))
	float InitialPoise = 1.0f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat")
	FDataTableRowHandle BalanceRow;
	
	// --------- Lock on 관련 ---------
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LockOn")
	FName LockOnSocketName;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|LockOn", meta=(ClampMin="-1.0", ClampMax="1.0"))
	float LockOnHeightRatio = 0.6f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|UI")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss|UI", meta=(UseComponentPicker, AllowedClasses="/Script/Engine.MeshComponent"))
	TArray<FComponentReference> TargetInfoMeshes;
	
	// -------------------------------
	
protected:
	
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	TObjectPtr<UTerEnemyMontageData> MontageData;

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
	
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	float DodgeDistance = 200.f;
	
	UPROPERTY(EditDefaultsOnly)
	float MaxPlayerDetectZOffset = 200.f;
	
	UFUNCTION()
	void HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);

	UFUNCTION()
	void HandleCombatReactionFinished(FTerCombatReactionResult Result);
	
	void InitAbilitySystemComponent();
	
	void OnDrawMontageBlendedIn(UAnimMontage* Montage);
	void OnDrawMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	
	void OnTurnMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void OnDodgeMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	
	void OnSheatheMontageBlendedIn(UAnimMontage* Montage);
	void OnSheatheMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	
	void EndDodgeInvulnerability();
	
	int32 CurrentAttackComboCount = 0;
	float AttackContactDepth = 20.f;
	float MaintainDistanceToPlayer = 0.f;
	FGuid DodgeInvulnerabilityHandle;
};
