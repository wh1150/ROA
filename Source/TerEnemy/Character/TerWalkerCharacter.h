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
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	virtual FVector GetDefaultLockOnPivotLocation() const override;
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const override;
	virtual UTerTargetInfoViewModel* CreateTargetInfoViewModel(UObject* Outer) override;
	virtual bool IsTargetWithinSightHeight(const ACharacter* Target) const override;
	virtual void OnTurnMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	
	// 스쿼드에서 적 발견 시
	virtual void OnSquadEngaged(ATerCharacter* Player);

	virtual bool StartAttack() { return true; }
	
	bool StartDraw();
	bool StartTurn(const float TargetYaw);
	virtual bool CanDodge() const;
	/** Draw 를 쓰는 Walker 가 아직 칼을 뽑지 않은 상태인지. Draw 몽타주가 없는 Walker 는 항상 false. */
	bool IsWeaponSheathed() const;
	bool StartDodge();
	bool StartSheathe();
	bool UpdateTurnToYaw(float DeltaTime);
	void DropWeapon();
	bool RequestDodge();
	
	virtual bool IsAttackActive() const;
	virtual void CancelCombatAbilities();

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

	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AvoidanceProbability = 0.2f;
	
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
	virtual void InitAbilitySystemComponent();
	virtual bool ShouldEnterHitReactState(const FTerCombatReactionResult& Result) const { return true; }
	
	UPROPERTY(EditDefaultsOnly, Category="Animation")
	TObjectPtr<UTerEnemyMontageData> MontageData;

private:

	UPROPERTY(EditDefaultsOnly, Category="Animation")
	float DodgeDistance = 200.f;
	
	UPROPERTY(EditDefaultsOnly)
	float MaxPlayerDetectZOffset = 200.f;
	
	UFUNCTION()
	void HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);

	UFUNCTION()
	void HandleCombatReactionFinished(FTerCombatReactionResult Result);

	void OnDrawMontageBlendedIn(UAnimMontage* Montage);
	void OnDrawMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted);
	void OnDrawMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	
	void OnDodgeMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	
	void OnSheatheMontageBlendedIn(UAnimMontage* Montage);
	void OnSheatheMontageEnded(UAnimMontage* Montage, bool bInterrupted);
	
	void EndDodgeInvulnerability();
	
	FGuid DodgeInvulnerabilityHandle;
};
