#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "ModularCharacter.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Player/Component/TerLockOnTarget.h"
#include "UI/TargetInfo/TerTargetInfoProvider.h"
#include "AI/Perception/TerSightHeightPolicy.h"
#include "World/Event/TerEventPlayerDetection.h"
#include "World/Spawn/TerDeathDropSource.h"
#include "TerWalkerCharacter.generated.h"

class UTerCommonEnemyMontageData;
class UTerSoundCatalogComponent;
class ATerCharacter;
class UTerAbilitySet;
class UTerEnemyCombatComponent;
class UTerPoiseComponent;
class UTerDamageReceiverComponent;
class UTerHitVFXComponent;
class UTerEnemyAttributeSet;
class UTerAbilitySystemComponent;
class ATerWalkerAIController;
class UMotionWarpingComponent;
class UAIHurtboxComponent;
struct FTerGameplayEffectContext;
struct FTerCombatHitData;
struct FTerDamageResolution;

UCLASS()
class TERENEMY_API ATerWalkerCharacter : public AModularCharacter, public IAbilitySystemInterface, public ITerDamageable, public ITerLockOnTarget, public ITerTargetInfoProvider, public ITerSightHeightPolicy, public ITerEventPlayerDetection, public ITerDeathDropSource
{
	GENERATED_BODY()

public:
	ATerWalkerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="AI|Combat", meta=(Categories="Ter.Character.Type.Enemy"))
	FGameplayTag TargetRankTag;

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	float GetKillNuxReward() const;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	virtual FVector GetDefaultLockOnPivotLocation() const override;
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const override;
	virtual UTerTargetInfoViewModel* CreateTargetInfoViewModel(UObject* Outer) override;
	virtual bool IsTargetWithinSightHeight(const ACharacter* Target) const override;
	virtual void GetActorEyesViewPoint(FVector& OutLocation, FRotator& OutRotation) const override;
	virtual void OnTurnMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	
	virtual bool OnSquadJoined(ATerCharacter* Player);
	virtual bool ForceDetectPlayer(ATerCharacter* Player) override;
	virtual bool StartAttack() { return true; }
	virtual bool CanDodge() const { return true; }
	virtual bool StartDodge();
	virtual bool IsAttackActive() const { return false; };
	virtual void CancelCombatAbilities() {};
	
	bool StartTurn(const float TargetYaw);
	// StartTurn 이 쓸 Turn 몽타주 묶음. 자세에 따라 다른 Turn 을 쓰는 Walker 가 재정의한다.
	virtual const UTerCommonEnemyMontageData* GetTurnMontageData() const { return CommonMontageData; }
	bool UpdateTurnToYaw(float DeltaTime);
	void DropWeapon();
	bool RequestDodge();
	
	bool bIsDodging = false;
	bool bTurnMontageEnded = false;
	bool bTurnMontageInterrupted = false; 
	bool bPlayerDead = false;
	
	float DefaultWalkSpeed = 700.f;
	float StrafeWalkSpeed = 200.f;
	double LastAttackEndTime = 0.f;
	FVector HomeLocation = FVector::ZeroVector;
	FRotator HomeRotation = FRotator::ZeroRotator;
	
	UPROPERTY()
	TObjectPtr<ATerCharacter> TargetPlayer;
	
	UPROPERTY()
	TObjectPtr<ATerWalkerAIController> AIController;

	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AvoidanceProbability = 0.1f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float MinAvoidanceDistance = 300.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|Combat")
	TObjectPtr<UAIHurtboxComponent> Hurtbox;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UMotionWarpingComponent> MotionWarpingComponent;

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
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="0"))
	float KillNuxReward = 50.0f;

	virtual void InitAbilitySystemComponent();
	virtual bool ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const { return true; }
	
private:
	virtual void SetPendingDrop(const FTerPendingDrop& Drop) override;
	virtual FTerPendingDrop ConsumePendingDrop() override;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Drop")
	FName DropAttachSocket;

	UPROPERTY(Transient)
	FTerPendingDrop PendingDrop;

	bool bDeathDropConsumed = false;

	UPROPERTY(EditDefaultsOnly, Category="Animation")
	TObjectPtr<UTerCommonEnemyMontageData> CommonMontageData;
	
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	float DodgeDistance = 200.f;
	
	UPROPERTY(EditDefaultsOnly, Category="AI|Perception")
	FName SightSocketName = TEXT("head");
	
	UPROPERTY(EditDefaultsOnly)
	float MaxPlayerDetectZOffset = 200.f;
	
	UFUNCTION()
	void HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);

	UFUNCTION()
	void HandleCombatReactionFinished(FTerCombatReactionResult Result);

	void OnDodgeMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	void HandleHitSound(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& HitData, const FTerDamageResolution& Resolution);
	
	FDelegateHandle HitSoundDelegateHandle;
};
