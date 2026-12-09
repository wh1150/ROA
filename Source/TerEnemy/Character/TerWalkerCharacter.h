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
class ATerWalkerPatrolZone;
class UMotionWarpingComponent;
class UAIHurtboxComponent;
class UTerScannableComponent;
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

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="AI|Combat")
	virtual bool ForceDetectPlayer(ATerCharacter* Player) override;
	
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
	virtual bool StartAttack() { return true; }
	virtual bool CanDodge() const;
	virtual bool StartDodge();
	virtual bool IsAttackActive() const { return false; };
	virtual void CancelCombatAbilities() {};
	// 발견 지점 이탈로 복귀해야 할 때, 끝까지 마쳐야 하는 행동(돌진 등) 중이면 true. 끝난 뒤 복귀한다.
	virtual bool ShouldDeferEngageLeash() const { return false; }
	virtual void SetCombatAnimUpdate(bool bInCombat);
	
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

	// --------- 평시(플레이어 미발견) 이동 ---------
	// 순찰·배회를 하는 종류인가. 제자리 개체(저격·미니건)는 false.
	virtual bool SupportsIdleMovement() const { return true; }
	// 플레이어를 놓치는 거리. 순찰 스쿼드가 전원 놓침을 판단할 때 쓴다.
	virtual float GetPlayerLoseDistance() const { return 1800.f; }
	// 속한 순찰 스쿼드 액터. ATerWalkerPatrolZone 이 설정한다.
	ATerWalkerPatrolZone* GetPatrolZone() const;
	TWeakObjectPtr<ATerWalkerPatrolZone> PatrolZone;

	// 순찰 스쿼드에 없을 때 첫 지점(HomeLocation) 둘레를 배회하는 반경. 0 이면 배회하지 않고 제자리에 선다.
	UPROPERTY(EditAnywhere, Category="AI|Idle Movement", meta=(Units="cm", ClampMin="0.0"))
	float WanderRadius = 500.f;

	// 배회 중 한 지점에 도착한 뒤 쉬는 시간(최소, 최대)
	UPROPERTY(EditAnywhere, Category="AI|Idle Movement")
	FVector2D WanderWaitTime = FVector2D(2.f, 5.f);

	// 배회·순찰 걸음 속도
	UPROPERTY(EditAnywhere, Category="AI|Idle Movement", meta=(Units="cm/s", ClampMin="1.0"))
	float IdleWalkSpeed = 200.f;

	// 배회·순찰 중 지면 마찰. 낮을수록 방향을 천천히 바꿔 모서리를 둥글게 돈다(속력은 유지). 전투 중에는 원래 값을 쓴다.
	UPROPERTY(EditAnywhere, Category="AI|Idle Movement", meta=(ClampMin="0.1"))
	float IdleTurnFriction = 2.f;

	// 배회·순찰 중 몸 회전 속도
	UPROPERTY(EditAnywhere, Category="AI|Idle Movement", meta=(Units="deg/s", ClampMin="1.0"))
	float IdleTurnRate = 120.f;

	UPROPERTY()
	TObjectPtr<ATerCharacter> TargetPlayer;
	
	UPROPERTY()
	TObjectPtr<ATerWalkerAIController> AIController;

	// 플레이어를 발견한 자기 위치에서 이 거리보다 멀어지면 추격을 멈추고 발견 위치로 돌아간다. 0 이면 쓰지 않는다.
	UPROPERTY(EditAnywhere, Category="AI|Combat", meta=(Units="cm", ClampMin="0.0"))
	float MaxEngageDistance = 3000.f;

	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AvoidanceProbability = 0.1f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float MinAvoidanceDistance = 300.f;

	UPROPERTY(EditDefaultsOnly, Category = "Combat", meta = (ClampMin = "0.0"))
	float DodgeCoolTime = 15.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="AI|Combat")
	TObjectPtr<UAIHurtboxComponent> Hurtbox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Scan")
	TObjectPtr<UTerScannableComponent> ScannableComponent;
	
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
	
	// BeginPlay 시점의 메시 설정. 인식이 끝나면 이 값으로 되돌린다(BP 에서 바꾼 값 존중).
	EVisibilityBasedAnimTickOption DefaultAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;
	bool bDefaultUpdateRateOptimizations = true;
	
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

	double NextAllowedDodgeTime = 0.0;
	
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
