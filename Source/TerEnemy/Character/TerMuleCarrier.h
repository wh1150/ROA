#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "Combat/Damage/TerDamageable.h"
#include "Player/Component/TerLockOnTarget.h"
#include "UI/TargetInfo/TerTargetInfoProvider.h"
#include "Interaction/TerInteractable.h"
#include "Combat/Execution/TerExecutionTarget.h"
#include "VFX/TerArmorVFXProfile.h"
#include "TerMuleCarrier.generated.h"

class UAIHurtboxComponent;
class UAnimMontage;
class UCameraShakeBase;
class UTerCameraMode;
class UTerGameplayAbility_Execution;
class UBoxComponent;
class UBossArmorComponent;
class UControlRigComponent;
class UControlRig;
class UNiagaraSystem;
class UTerAbilitySystemComponent;
class UTerEnemyAttributeSet;
class UTerMonsterDamageReceiverComponent;
class UTerCombatComponent;
class UTerAdaptivePoiseComponent;
class UTerSilkTrapAttackGroup;
class ATerSilkTrap;
class ATerSilkTrapSpider;

UENUM(BlueprintType)
enum class ETerMuleDeploymentPhase : uint8
{
	Idle,
	MineWindup,
	MineRecovery,
	SpiderWindup,
	SpiderRecovery
};

/** Baked polygons and the visibility slot selected for each leg's break. */
USTRUCT(BlueprintType)
struct TERENEMY_API FTerMuleLegDebris
{
	GENERATED_BODY()
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) FName EntryId;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TArray<FTerArmorDebrisPiece> Pieces;
	/** Authored from the parts review; hides only the selected polygons, preserving the other bones. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) int32 HiddenMaterialSlot = INDEX_NONE;
};

/** 머리에서 실크트랩을 살포하는 MULE. 몸체 + 관절 네 곳을 독립적으로 락온한다. */
UCLASS()
class TERENEMY_API ATerMuleCarrier : public ACharacter, public IAbilitySystemInterface,
	public ITerDamageable, public ITerLockOnTarget, public ITerTargetInfoProvider, public ITerInteractable, public ITerExecutionTarget
{
	GENERATED_BODY()
	friend class FTerMuleCarrierTest;
public:
	ATerMuleCarrier();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	virtual FVector GetDefaultLockOnPivotLocation() const override;
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const override;
	virtual TConstArrayView<FTerLockOnPointDefinition> GetLockOnPoints() const override { return LockOnPoints; }
	virtual bool TryGetLockOnPointLocation(FName PointId, FVector& OutLocation) const override;
	virtual UTerTargetInfoViewModel* CreateTargetInfoViewModel(UObject* Outer) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool CanInteract_Implementation(const ATerCharacter* Interactor) const override;
	virtual void GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const override;
	virtual bool ExecuteInteractionOption_Implementation(ATerCharacter* Interactor, const FTerInteractionOption& Option) override;
	UFUNCTION(BlueprintPure, Category="MULE|Combat") bool IsDowned() const { return bDowned; }
	// ITerExecutionTarget: 처형 어빌리티가 플레이어 쪽을 맡고, MULE은 비트에 맞춰 자기 자세와 이펙트만 바꾼다.
	virtual bool CanBeExecuted(const AActor* Executor) const override;
	virtual TSubclassOf<UTerGameplayAbility_Execution> GetExecutionAbilityClass() const override { return ExecutionAbilityClass; }
	virtual void BeginExecution(AActor* Executor) override;
	virtual USceneComponent* GetExecutionAnchor(ETerExecutionBeat Beat, FName& OutSocket, FTransform& OutRelative) const override;
	virtual void NotifyExecutionBeat(ETerExecutionBeat Beat) override;
	virtual void NotifyExecutionEnded(bool bCompleted) override;
	virtual UAnimMontage* GetExecutionMontage(ETerExecutionBeat Beat) const override;
	virtual TSubclassOf<UTerCameraMode> GetExecutionCameraMode() const override { return ExecutionCameraMode; }
	virtual TSubclassOf<UCameraShakeBase> GetExecutionCameraShake(bool bHeavy) const override { return bHeavy ? ExecutionHeavyShake : ExecutionLightShake; }

	/** A reflected blast damages only the closest intact front leg in its small explosion radius. */
	void ReceiveTrapExplosion(const FVector& Location, float Radius, float Damage,
		UAbilitySystemComponent* SourceASC, ATerSilkTrap* SourceTrap);
	/** Development cheat: strips both front-leg armors, which collapses the carrier like two reflected blasts. */
	void BreakFrontLegArmorForCheat();
	/** Development cheat: kills the carrier through its normal death (power-down, own mines, corpse, spiders). Ignored mid-execution. */
	void KillForCheat();

	UFUNCTION(BlueprintCallable, Category="MULE|Deployment")
	void DeployTraps();
	/** 지뢰 살포와 근접 거미 소환을 BP에서 독립적으로 시작할 수 있다. */
	UFUNCTION(BlueprintCallable, Category="MULE|Deployment") void DeployMines();
	UFUNCTION(BlueprintCallable, Category="MULE|Deployment") void DeploySpiders();
	UFUNCTION(BlueprintPure, Category="MULE|Deployment")
	ETerMuleDeploymentPhase GetDeploymentPhase() const { return DeploymentPhase; }
	UFUNCTION(BlueprintPure, Category="MULE|Combat")
	int32 GetBrokenLegCount() const { return BrokenLegs.Num(); }
	UFUNCTION(BlueprintPure, Category="MULE|Combat")
	bool IsDestroyed() const { return bDestroyed; }

	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category="MULE|Effects") TArray<FTerMuleLegDebris> LegDebris;
	/** 처형 최종 폭발에서 나뉘는 여섯 덩어리(Head, 골반에서 떨어지는 Leg_FL/FR/BL/BR, 나머지 Body)의 뼈별 조각. 에디터 베이크로 채운다. */
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category="MULE|Execution") TArray<FTerMuleLegDebris> ExecutionDebris;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerAbilitySystemComponent> AbilitySystem;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerEnemyAttributeSet> Attributes;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerMonsterDamageReceiverComponent> DamageReceiver;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerCombatComponent> Combat;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerAdaptivePoiseComponent> Poise;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UBossArmorComponent> Armor;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UAIHurtboxComponent> BodyHurtbox;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UBoxComponent> ExecutionBounds;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TArray<TObjectPtr<UAIHurtboxComponent>> LegHurtboxes;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UControlRigComponent> ProceduralRig;
	UPROPERTY(EditDefaultsOnly, Category="MULE") TSubclassOf<UControlRig> ProceduralRigClass;
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerSilkTrapAttackGroup> SpiderGroup;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="MULE|LockOn") TArray<FTerLockOnPointDefinition> LockOnPoints;
	UPROPERTY(EditAnywhere, Category="MULE|Combat", meta=(ClampMin="1")) float InitialHealth = 10000.0f;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Combat") FName BodyLockOnBone = TEXT("Body_001");
	UPROPERTY(EditDefaultsOnly, Category="MULE|Deployment") FName LaunchBone = TEXT("Head");
	UPROPERTY(EditAnywhere, Category="MULE|Deployment") FVector LaunchOffset = FVector(0, 0, 60);
	/** SpiderMine와 Betty를 합한 한 번의 살포 수. 각 슬롯의 종류는 무작위다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MULE|Deployment", meta=(ClampMin="0", ClampMax="128")) int32 MineCount = 20;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MULE|Deployment", meta=(ClampMin="0", ClampMax="32")) int32 SpiderCount = 0;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Deployment") TSubclassOf<ATerSilkTrap> SpiderMineClass;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Deployment") TSubclassOf<ATerSilkTrap> BouncingBettyClass;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Deployment") TSubclassOf<ATerSilkTrapSpider> SpiderClass;
	/** 스케일 30인 기본 Sphere와 같은 15m 반경. */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="1", Units="cm")) float MineScatterOuterRadius = 1500.0f;
	/** 몸체와 다리의 보폭을 비워 두는 안쪽 반경. */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="0", Units="cm")) float MineScatterInnerRadius = 650.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Movement", meta=(ClampMin="0")) float FollowSpeed = 80.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Movement", meta=(ClampMin="100")) float FollowStopDistance = 650.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Movement", meta=(ClampMin="1")) float TurnSpeed = 60.0f;
	/** 정지 중에는 이 각도까지 발을 고정하고 몸체만 비튼다. */
	UPROPERTY(EditAnywhere, Category="MULE|Movement", meta=(ClampMin="1", ClampMax="45", Units="deg")) float BodyTurnThreshold = 20.0f;
	/** 다리 회전을 시작한 뒤에는 더 작은 각도까지 정렬해 경계에서 재시작하지 않는다. */
	UPROPERTY(EditAnywhere, Category="MULE|Movement", meta=(ClampMin="0", Units="deg")) float BodyTurnStopAngle = 5.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Animation", meta=(ClampMin="1.0")) float RiseDuration = 3.6f;
	UPROPERTY(EditAnywhere, Category="MULE|Animation", meta=(ClampMin="0")) float IdleBobHeight = 3.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Animation", meta=(ClampMin="0")) float LaunchBodyLift = 25.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Animation", meta=(ClampMin="0")) float LaunchRecoilDepth = 18.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Animation", meta=(ClampMin="0.05")) float MineWindupTime = 0.65f;
	UPROPERTY(EditAnywhere, Category="MULE|Animation", meta=(ClampMin="0.1")) float MineRecoveryTime = 1.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Animation", meta=(ClampMin="0.05")) float SpiderWindupTime = 0.45f;
	UPROPERTY(EditAnywhere, Category="MULE|Animation", meta=(ClampMin="0.1")) float SpiderRecoveryTime = 0.55f;
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="100")) float SpiderLaunchDistance = 650.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="0.1")) float LaunchDuration = 1.07f;
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="0")) float LaunchArcHeight = 300.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="0")) float AggroRadius = 2000.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="0")) float FirstLaunchDelay = 1.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="0")) float DeploymentCooldown = 10.0f;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Effects") TObjectPtr<UNiagaraSystem> ExplosionFX;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Effects") TObjectPtr<UNiagaraSystem> LegBreakFX;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Effects") TObjectPtr<UNiagaraSystem> RiseSteamFX;
	UPROPERTY(EditAnywhere, Category="MULE|Effects", meta=(ClampMin="0.1")) float DeathLifeSpan = 3.0f;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TSubclassOf<UTerGameplayAbility_Execution> ExecutionAbilityClass;
	/** 정면 우측에서 몸체로 뛰어올라 붙는 동작. Land 섹션 시작이 몸체에 올라서는 순간이다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionClimbMontage;
	/** 날뛰는 몸체를 붙잡고 중심을 잡는 반복 동작. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionClingMontage;
	/** 머리 위에서 마구 베는 3연타. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionSlashMontage;
	/** 양팔을 벌린 백플립. Land 섹션 시작이 땅에 닿는 순간이다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionBackflipMontage;
	/** Ter.Camera.Profile.Execution.* 샷을 가진 RideShot 카메라 모드. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TSubclassOf<UTerCameraMode> ExecutionCameraMode;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TSubclassOf<UCameraShakeBase> ExecutionLightShake;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TSubclassOf<UCameraShakeBase> ExecutionHeavyShake;
	/** 매달리는 자리: 이 뼈 위치에서 액터 기준(X 앞, Y 오른쪽, Z 위) 오프셋, 액터 정면을 본다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") FName ExecutionMountBone = TEXT("Body_008");
	UPROPERTY(EditAnywhere, Category="MULE|Execution", meta=(Units="cm")) FVector ExecutionMountOffset = FVector(-30, 45, 150);
	/** 마구 베는 자리: 머리 위, 몸체 쪽(뒤)을 본다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") FName ExecutionSlashBone = TEXT("Head");
	UPROPERTY(EditAnywhere, Category="MULE|Execution", meta=(Units="cm")) FVector ExecutionSlashOffset = FVector(0, 0, 140);
	/** 앞을 들어 날뛸 때의 몸 피치(+면 앞이 들린다)와 다시 고꾸라질 때의 피치. */
	UPROPERTY(EditAnywhere, Category="MULE|Execution", meta=(Units="deg")) float ExecutionBuckPitch = 28.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Execution", meta=(Units="deg")) float ExecutionSlamPitch = -32.0f;
	/** 처형 폭발로 나뉜 덩어리가 남아 있는 시간. */
	UPROPERTY(EditAnywhere, Category="MULE|Execution", meta=(ClampMin="0.1")) float ExecutionWreckLifeSpan = 8.0f;
	/** 앞다리 둘이 부서져 엎드린 뒤 다시 일어나기 시작할 때까지(처형 가능 시간 포함). */
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(ClampMin="1.2", Units="s")) float GroggyDuration = 3.0f;
	/** 부서진 앞다리(그루터기)로 다시 일어나는 시간. */
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(ClampMin="0.2", Units="s")) float RecoverDuration = 1.6f;
	/** 그루터기로 선 자세: 앞으로 숙이는 각도와 몸을 낮추는 높이. */
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(Units="deg")) float BrokenStancePitch = -8.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(ClampMin="0", Units="cm")) float BrokenStanceDrop = 35.0f;
	/** 부서진 앞다리에서 남아 맞을 수 있는 윗부분 뼈(FL, FR). 없으면 그 다리는 더 맞지 않는다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Groggy") FName StumpBoneFL = TEXT("Leg_FL_Mid");
	UPROPERTY(EditDefaultsOnly, Category="MULE|Groggy") FName StumpBoneFR = TEXT("Leg_FR_Mid");
	/** 전원이 꺼지듯 몸체가 연달아 터지며 주저앉는 시간. 끝나면 시체로 굳는다. */
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0.5", Units="s")) float PowerDownDuration = 2.4f;
	/**
	 * 서 있다 죽을 때: 오른쪽 다리는 디딘 채 몸체가 왼쪽으로 넘어가며(롤, 왼쪽 이동) 내려앉고, StandingImpactTime에 바닥에 쿵 닿아
	 * 흙폭발과 함께 SlumpEmbed만큼 박힌다. 깨어나던 중이면 그때의 기상 정도만큼만 넘어간다.
	 */
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0", Units="cm")) float SlumpDrop = 190.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(Units="deg")) float SlumpPitch = -4.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(Units="deg")) float SlumpRoll = 26.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(Units="cm")) float SlumpShift = 40.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0", Units="cm")) float SlumpEmbed = 12.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0.4", Units="s")) float StandingImpactTime = 1.3f;
	/**
	 * 그로기(엎드림·일어나는 중) 때 죽을 때: 다리 실린더 힘이 빠져 몸체가 바닥으로 내려앉고(DownedDeathDrop, GroggyImpactTime에 착지),
	 * GroggyHeadBreakTime에 머리가 터져 날아간 뒤 그 자리에서 GroggySpiderDelay부터 거미가 나온다.
	 */
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0", Units="cm")) float DownedDeathDrop = 140.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0.1", Units="s")) float GroggyImpactTime = 1.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0", Units="s")) float GroggyHeadBreakTime = 1.2f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0", Units="s")) float GroggySpiderDelay = 1.6f;
	/** 무거운 몸체가 바닥에 닿을 때 터지는 흙폭발. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Death") TObjectPtr<UNiagaraSystem> GroundImpactFX;
	/** 시체의 머리에서 기어 나오는 거미 수와 시점(서서 사망 기준; 그로기 사망은 GroggySpiderDelay), 간격, 기어 내려오는 속도. */
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0", ClampMax="8")) int32 CorpseSpiderCount = 3;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0", Units="s")) float CorpseSpiderDelay = 3.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0", Units="s")) float CorpseSpiderInterval = 0.5f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="10", Units="cm/s")) float CorpseSpiderCrawlSpeed = 260.0f;

	UFUNCTION(BlueprintImplementableEvent, Category="MULE|Combat") void OnLegArmorBroken(FName LegId);
	UFUNCTION(BlueprintImplementableEvent, Category="MULE|Combat") void OnMuleDestroyed();
	UFUNCTION(BlueprintImplementableEvent, Category="MULE|Combat") void OnMuleDowned();
	/** Kills the downed MULE immediately (no execution presentation). */
	UFUNCTION(BlueprintCallable, Category="MULE|Combat") void FinishExecution();
	UFUNCTION() void MapRig(UControlRigComponent* Component);
	UFUNCTION() void UpdateRigPresentation(UControlRigComponent* Component);

private:
	/** bExecutionFinale: 처형 마무리. 메시를 머리·다리 넷·몸체 여섯 덩어리로 나눠 날린다. */
	void DestroyMule(bool bExecutionFinale = false);
	/** ExecutionDebris 덩어리를 지금 자세 그대로 용접 덩어리로 날린다. OnlyEntry가 있으면 그 덩어리만. */
	void SpawnWreckChunks(FName OnlyEntry = NAME_None);
	/** 기존 사망 처리 뒤 전원이 꺼지듯 주저앉아 시체로 남고, 거미가 기어 나온다. */
	void BeginPowerDown();
	void UpdateCorpse(float DeltaSeconds);
	void SpawnCorpseSpider(int32 Index);

	void SpawnPartDebris(const FTerMuleLegDebris& Part, const FVector& Origin, const FVector& Away, const FVector& Velocity) const;
	void SpawnExecutionFX(UNiagaraSystem* System, const FVector& Location, float Scale) const;
	void ApplyExecutionPose(double& Pitch, double& Roll, FVector& Offset, float DeltaSeconds);
	void EnterDownedState();
	void CheckBrokenLegs(const FHitResult* Hit);
	void PresentLegBreak(int32 LegIndex, const FHitResult* Hit);
	void UpdateRigBrokenLegs();
	bool FindLandingLocation(const FVector& Desired, FVector& OutLocation) const;
	ATerSilkTrap* SpawnTrap(TSubclassOf<ATerSilkTrap> Class, const FVector& LandingLocation, bool bFoldAndSpin = false);
	void LaunchMines();
	void ReleasePendingMines(float Elapsed);
	void LaunchSpiders();
	void UpdateDeployment(float DeltaSeconds);
	void UpdateBodyPresentation(float DeltaSeconds);
	void UpdateSteam(float DeltaSeconds);
	void EmitSteamOutlet(int32 OutletIndex);
	void BeginEngagement();
	void UpdateFacing(const FVector& Direction, float DeltaSeconds, bool bTranslating);
	bool HasLiveTraps();
	FVector GetMineLandingCandidate() const;
	TSet<FName> BrokenLegs;
	int32 BrokenLegMask = 0;
	TArray<TWeakObjectPtr<ATerSilkTrap>> LiveTraps;
	TArray<FVector> PendingMineLandings;
	int32 NextMineIndex = 0;
	bool bTurningWithLegs = false;
	float BodyAimYaw = 0.0f;
	double NextDeploymentTime = 0.0;
	bool bEngaged = false;
	float WakeElapsed = 0.0f;
	uint16 RiseSteamMask = 0;
	float RiseSteamProgress[12] = {};
	float MotionSteamDelays[12] = {};
	float SteamPulseCooldown = 0.0f;
	float PreviousSteamYaw = 0.0f;
	bool bSteamMotionActive = false;
	UPROPERTY(VisibleInstanceOnly, Category="MULE|Animation") float WakeProgress = 0.0f;
	bool bWaitingForWaveEnd = false;
	bool bDestroyed = false;
	UPROPERTY(VisibleInstanceOnly, Category="MULE|Combat") bool bDowned = false;
	float DownedElapsed = 0.0f;
	/** 엎드림은 한 번뿐이다: 다시 일어난 뒤에는 앞다리가 부서져 있어도 다시 엎드리지 않는다. */
	bool bCollapsedOnce = false;
	UPROPERTY(VisibleInstanceOnly, Category="MULE|Combat") bool bRecovering = false;
	float RecoverElapsed = 0.0f;
	/** 리그에 넘기는 엎드림 시각. 일어날 때 거꾸로 감아 발을 원래 디딘 자리로 되돌린다. 서 있으면 -1. */
	double RigDownedTime = -1.0;
	FTransform RecoverFromPose;
	bool bPoweringDown = false;
	float CorpseElapsed = 0.0f;
	int32 PowerDownBursts = 0;
	int32 CorpseSpidersSpawned = 0;
	bool bDiedWhileDown = false;
	FTransform PowerDownFromPose;
	/** 죽은 순간의 기상 정도(서서 사망이 넘어가는 크기). */
	float DeathWakeProgress = 1.0f;
	bool bCorpseImpactDone = false;
	bool bCorpseHeadBroken = false;
	/** 그로기 사망에서 머리가 날아간 자리(거미 출발점). */
	FVector CorpseSpiderOrigin = FVector::ZeroVector;
	bool bQueueSpiders = false;
	ETerMuleDeploymentPhase DeploymentPhase = ETerMuleDeploymentPhase::Idle;
	float PhaseElapsed = 0.0f;
	float PresentationTime = 0.0f;
	FTransform BodyPresentation;
	FVector LegBreakPushWorld = FVector::ZeroVector;
	float LegBreakReactionElapsed = 1.2f;
	UPROPERTY(VisibleInstanceOnly, Category="MULE|Execution") bool bExecutionActive = false;
	bool bEndingPlay = false;
	ETerExecutionBeat ExecutionBeat = ETerExecutionBeat::Climb;
	float ExecutionBeatElapsed = 0.0f;
	/** 비트가 바뀐 순간의 자세(다음 곡선의 출발점). */
	double ExecutionFromPitch = 0.0;
	FVector ExecutionFromOffset = FVector::ZeroVector;
	double LastExecutionPitch = 0.0;
	FVector LastExecutionOffset = FVector::ZeroVector;
	/** 검 꽂힘·머릿속 폭발로 머리가 튀는 정도(감쇠). */
	float ExecutionJolt = 0.0f;
	FVector2D ExecutionJoltAxis = FVector2D::ZeroVector;
};
