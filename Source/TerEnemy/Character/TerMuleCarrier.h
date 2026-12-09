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
#include "Curves/CurveFloat.h"
#include "Character/TerMuleShockwaveComponent.h"
#include "World/Spawn/TerDeathDropSource.h"
#include "TerMuleCarrier.generated.h"

class UAIHurtboxComponent;
class UAnimMontage;
class UAnimSequence;
class UTerMuleExecutionComponent;
class UCameraShakeBase;
class UTerCameraMode;
class UTerGameplayAbility_Execution;
class UBoxComponent;
class UBossArmorComponent;
class UControlRigComponent;
class UControlRig;
class UNiagaraSystem;
class UNiagaraComponent;
class UPointLightComponent;
class AStaticMeshActor;
class UTerAbilitySystemComponent;
class UTerEnemyAttributeSet;
class UTerMonsterDamageReceiverComponent;
class UTerSoundCatalogComponent;
class ATerSilkTrapBouncingBetty;
class UTerCombatComponent;
class UTerAdaptivePoiseComponent;
class UTerScannableComponent;
class UTerSilkTrapAttackGroup;
class ATerSilkTrap;
class ATerSilkTrapSpider;
struct FTerCombatHitDispatchParams;

UENUM(BlueprintType)
enum class ETerMuleDeploymentPhase : uint8
{
	Idle,
	MineWindup,
	MineRecovery,
	SpiderWindup,
	SpiderRecovery
};

/** Fixed switch inputs of SC_Mule_Joint. */
UENUM()
enum class ETerMuleMotorPattern : uint8 { Jump, Combo, Plant, Push, Sweep };

/** 점프 내려찍기: 웅크림 → 공중 → 착지 후 회복. 근접 앞발 내려찍기: 앞발 들기 → 내려찍기 → 회복. */
UENUM(BlueprintType)
enum class ETerMuleSlamPhase : uint8
{
	None,
	Crouch,
	Air,
	Recover,
	StompRaise,
	StompStrike,
	StompRecover,
	BulldozerGather,
	BulldozerStrike,
	BulldozerHold,
	BulldozerDash,
	BulldozerRecover,
	BulldozerWindup,
	BulldozerPush,
	ComboStomp,
	StompSweep,
	HeavyPlant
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

/** 처형 폭발 때 작은 부품 몇 개를 따로 떼어 멀리 날리고, 크기에 맞는 연기 꼬리를 남긴다. */
USTRUCT(BlueprintType)
struct TERENEMY_API FTerMuleFlyingPartSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="8")) int32 Count = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="cm/s")) float Speed = 2600.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UNiagaraSystem> SmokeTrailFX;
	/** 연기 크기 = 부품 반지름(cm) × 이 값, Min/Max로 제한. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float SmokeScalePerCm = 0.06f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float SmokeScaleMin = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float SmokeScaleMax = 2.5f;
	/** 초당 연기 입자 수(User.SpawnRate). 높을수록 꼬리가 끊기지 않고 이어진다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float SmokeSpawnRate = 300.0f;
	/** 연기를 뿜는 시간(월드 시간). 그 뒤 방출만 멈추고 남은 연기는 흩어진다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="s")) float SmokeTime = 2.0f;
};

/** 머리에서 실크트랩을 살포하는 MULE. 몸체 + 관절 네 곳을 독립적으로 락온한다. */
UCLASS()
class TERENEMY_API ATerMuleCarrier : public ACharacter, public IAbilitySystemInterface,
	public ITerDamageable, public ITerLockOnTarget, public ITerTargetInfoProvider,
	public ITerInteractable, public ITerExecutionTarget, public ITerDeathDropSource
{
	GENERATED_BODY()
	friend class UTerMuleExecutionComponent;
	friend class FTerMuleCarrierTest;
public:
	ATerMuleCarrier();
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	virtual FVector GetDefaultLockOnPivotLocation() const override;
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const override;
	virtual TConstArrayView<FTerLockOnPointDefinition> GetLockOnPoints() const override { return LockOnPoints; }
	virtual bool TryGetLockOnPointLocation(FName PointId, FVector& OutLocation) const override;
	/** 근접 자동 조준은 몸 중심 대신 공격자와 더 가까운 앞다리를 겨눈다(부서진 다리 제외, 몸이 더 가깝거나 다운·파괴 시 몸 중심). */
	virtual bool TryGetAttackAimLocation(const AActor* Attacker, FVector& OutLocation) const override;
	virtual void CommitAttackAim(const AActor* Attacker) override;
	virtual UTerTargetInfoViewModel* CreateTargetInfoViewModel(UObject* Outer) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool CanInteract_Implementation(const ATerCharacter* Interactor) const override;
	virtual void GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const override;
	virtual bool ExecuteInteractionOption_Implementation(ATerCharacter* Interactor, const FTerInteractionOption& Option) override;
	UFUNCTION(BlueprintPure, Category="MULE|Combat") bool IsDowned() const { return bDowned; }
	// ITerExecutionTarget: 처형 어빌리티가 플레이어 쪽을 맡고, MULE은 비트에 맞춰 자기 자세와 이펙트만 바꾼다.
	virtual bool CanBeExecuted(const AActor* Executor) const override;
	virtual TSubclassOf<UTerGameplayAbility_Execution> GetExecutionAbilityClass() const override { return ExecutionAbilityClass; }
	virtual void BeginExecution(AActor* Executor) override;
	virtual bool UsesHackingExecution() const override { return true; }
	virtual TSubclassOf<UAnimInstance> GetExecutionAnimClass() const override { return ExecutionAnimClass; }
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE|Execution") TObjectPtr<UTerMuleExecutionComponent> ExecutionPresentation;
	virtual USceneComponent* GetExecutionAnchor(ETerExecutionBeat Beat, FName& OutSocket, FTransform& OutRelative) const override;
	virtual void NotifyExecutionBeat(ETerExecutionBeat Beat) override;
	virtual void NotifyExecutionEnded(bool bCompleted) override;
	virtual UAnimMontage* GetExecutionMontage(ETerExecutionBeat Beat) const override;
	virtual TSubclassOf<UTerCameraMode> GetExecutionCameraMode() const override { return ExecutionCameraMode; }
	virtual TSubclassOf<UCameraShakeBase> GetExecutionCameraShake(bool bHeavy) const override { return bHeavy ? ExecutionHeavyShake : ExecutionLightShake; }
	virtual TSubclassOf<UCameraShakeBase> GetExecutionFinaleCameraShake() const override { return ExecutionFinaleShake; }
	virtual TArray<FTerExecutionCameraCue> GetExecutionCameraCues() const override { return ExecutionCameraCues; }
	/** Starts the compress-then-push distortion ring at Location; Scale 1 is the execution finale blast. */
	UTerMuleShockwaveComponent* SpawnBlastShockwave(const FVector& Location, float Scale);

	/** Reflected blasts near an intact front leg go through ApplyTrapImpact; only Betty blasts also break the armor gauge. */
	void ReceiveTrapExplosion(const FVector& Location, float Radius, float Damage,
		UAbilitySystemComponent* SourceASC, ATerSilkTrap* SourceTrap);
	/** 트랩 충돌 HP 피해(현재 장갑의 피해 감소를 받고, 이 피해로는 장갑이 깎이지 않음). bBreakArmor면 이어서 장갑 최대치의 33.4%를 깎는다. */
	void ApplyTrapImpact(const FVector& Origin, const FVector& HitPoint, float Damage, int32 ContactLeg,
		UAbilitySystemComponent* SourceASC, ATerSilkTrap* SourceTrap, bool bBreakArmor);
	/** 뮬 전체의 단일 장갑에 최대치의 33.4%를 한 번 적용한다. */
	void ApplyMineLandingDamage(int32 ContactLeg = 0);
	/** Current sole/stump contacts for nearby melee-spider path preferences; no physical obstacle is created. */
	void GetSpiderAvoidanceContacts(TArray<FVector, TInlineAllocator<4>>& OutContacts) const;
	bool TryCrushPrimedBetty(ATerSilkTrapBouncingBetty* Betty, bool bLandingPose = false, bool bFrontFeetOnly = false);
	/** A re-hit inverted Betty sweeps into the front feet without needing a stomp or jump. */
	bool TryHitSlidingBetty(ATerSilkTrapBouncingBetty* Betty, const FVector& From, const FVector& To);
	bool GetBettySlideTarget(FVector& Left, FVector& Right) const;
	bool IsBettySlideInReach(const ATerSilkTrapBouncingBetty& Betty, const FVector& From, const FVector& To) const;
	/** Development cheat: three mine contacts, fully depleting the shared front armor. */
	void BreakFrontLegArmorForCheat();
	/** Development cheat: strips the shared armor by hitting either front leg (0 = FL, 1 = FR). */
	void BreakFrontLegForCheat(int32 LegIndex);
	/** Development cheat: kills the carrier through its normal death (power-down, own mines, corpse, spiders). Ignored mid-execution. */
	void KillForCheat();
	/** Development cheat: starts the jump slam at Target right away (alive, standing, not already slamming). */
	void SlamForCheat(AActor* Target);
	/** Development cheat: starts the close front-leg stomp at Target right away (same conditions as SlamForCheat). */
	void StompForCheat(AActor* Target);
	void BulldozerForCheat(AActor* Target);
	/** Development preview: repeat only the bulldozer, returning to the starting transform between takes. */
	void SetBulldozerLoopForCheat(AActor* Target, bool bEnable) { SetMeleeLoopForCheat(Target, bEnable, ETerMuleSlamPhase::BulldozerWindup); }
	void SetMeleeLoopForCheat(AActor* Target, bool bEnable, ETerMuleSlamPhase Pattern);
#if WITH_EDITOR
	/** Starts the Ter.Mule.PIEAutoLoop preview loop in PIE, if its map filter allows this map. */
	void StartPIEAutoLoop();
#endif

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
	/** 첫 지뢰 착지로 앞다리에서 터져 나가는 부품(파츠 프리뷰의 뒷다리 삭제를 앞다리에 대응). 에디터 베이크로 채운다. */
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category="MULE|Effects") TArray<FTerMuleLegDebris> LegDamageDebris;
	/** 처형 최종 폭발에서 나뉘는 여섯 덩어리(Head, 골반에서 떨어지는 Leg_FL/FR/BL/BR, 나머지 Body)의 뼈별 조각. 에디터 베이크로 채운다. */
	UPROPERTY(VisibleDefaultsOnly, BlueprintReadOnly, Category="MULE|Execution") TArray<FTerMuleLegDebris> ExecutionDebris;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerAbilitySystemComponent> AbilitySystem;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerEnemyAttributeSet> Attributes;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerMonsterDamageReceiverComponent> DamageReceiver;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerSoundCatalogComponent> SoundCatalogComponent;
	FDelegateHandle HitSoundDelegateHandle;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerCombatComponent> Combat;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerAdaptivePoiseComponent> Poise;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UBossArmorComponent> Armor;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UAIHurtboxComponent> BodyHurtbox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Scan")
	TObjectPtr<UTerScannableComponent> ScannableComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UBoxComponent> ExecutionBounds;
	/** 비상 상태(두 앞다리 없이 다시 선 뒤)에 사이렌처럼 천천히 점멸하는 빨간 불. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UPointLightComponent> EmergencyLight;
	/** 몸 전체(피직스 에셋 바디)가 플레이어를 막고, 겹치면 수평으로 밀어낸다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<class UTerMuleBodyBlockComponent> BodyBlock;
	UPROPERTY(VisibleAnywhere, Category="MULE") TObjectPtr<class UTerMuleDiveCollider> DiveCollider;
	UPROPERTY() TObjectPtr<class UCameraShakeSourceComponent> BulldozerRumbleSource;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TArray<TObjectPtr<UAIHurtboxComponent>> LegHurtboxes;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="MULE") TObjectPtr<UControlRigComponent> ProceduralRig;
	UPROPERTY(EditDefaultsOnly, Category="MULE") TSubclassOf<UControlRig> ProceduralRigClass;
	UPROPERTY(EditDefaultsOnly, Instanced, BlueprintReadOnly, Category="MULE") TObjectPtr<UTerSilkTrapAttackGroup> SpiderGroup;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="MULE|LockOn") TArray<FTerLockOnPointDefinition> LockOnPoints;
	/**
	 * 평타만으로 장갑(5000, 장갑 피해 배수 0.3, 장갑이 남아 있는 동안 HP 피해 0.65배)을 다 깨는 동안 HP는 약 0.65×5000/0.3 = 10833 줄어든다.
	 * 그 시점에 40%가 남도록 초기 체력을 10833 / 0.6으로 잡는다.
	 */
	UPROPERTY(EditAnywhere, Category="MULE|Combat", meta=(ClampMin="1")) float InitialHealth = 18056.0f;
	/**
	 * 장갑이 조금이라도 남아 있으면 HP 피해에 늘 이 배수를 곱한다(장갑 양에 비례해 줄지 않는다). 장갑이 다 깨지면 그대로 받는다.
	 * 공용 장갑의 비례 감소(MaxDamageReduction)는 뮬이 피격을 처리하는 동안만 끈다.
	 */
	UPROPERTY(EditAnywhere, Category="MULE|Combat", meta=(ClampMin="0.01", ClampMax="1")) float ArmoredHealthDamageMultiplier = 0.65f;
	/**
	 * 베티가 뮬에 부딪혀(쳐낸 폭발·미끄러진 오류 베티·밟은 베티) 주는 HP 피해. 워커 등은 베티 쪽 값(2000)을 그대로 받는다.
	 * 세 번 모두 장갑이 남은 채 맞으면 0.65배씩(합 1.95배) 적용되어 초기 체력의 약 60%가 깎인다.
	 */
	UPROPERTY(EditAnywhere, Category="MULE|Combat", meta=(ClampMin="0")) float BettyImpactDamage = 5556.0f;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Combat") FName BodyLockOnBone = TEXT("Body_001");
	/** 근접 자동 조준이 겨누는 왼쪽·오른쪽 앞다리 소켓(또는 본). 애니메이션을 따라간다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|AttackAim") FName AttackAimLeftLegSocket = TEXT("Leg_FL_Lower05");
	UPROPERTY(EditDefaultsOnly, Category="MULE|AttackAim") FName AttackAimRightLegSocket = TEXT("Leg_FR_Lower05");
	/** 소켓 공간 오프셋. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|AttackAim") FVector AttackAimLegOffset = FVector::ZeroVector;
	/** 직전에 겨눈 다리를 유지하는 여유(cm). 반대 다리가 이만큼 더 가까워야 바꾼다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|AttackAim", meta=(ClampMin="0")) float AttackAimLegSwitchMargin = 40.0f;
	/** 앞다리가 몸보다 이만큼(cm) 더 멀어도 앞다리를 겨눈다. 몸에 붙었을 때도 앞다리를 조준하게 한다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|AttackAim", meta=(ClampMin="0")) float AttackAimLegBodyMargin = 250.0f;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Deployment") FName LaunchBone = TEXT("Head");
	UPROPERTY(EditAnywhere, Category="MULE|Deployment") FVector LaunchOffset = FVector(0, 0, 60);
	/** SpiderMine와 Betty를 합한 한 번의 살포 수. 각 슬롯의 종류는 무작위다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MULE|Deployment", meta=(ClampMin="0", ClampMax="128")) int32 MineCount = 14;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MULE|Deployment", meta=(ClampMin="0", ClampMax="32")) int32 SpiderCount = 0;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Deployment") TSubclassOf<ATerSilkTrap> SpiderMineClass;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Deployment") TSubclassOf<ATerSilkTrap> BouncingBettyClass;
	/** 살포하는 지뢰(바운싱 베티)의 폭발 이펙트·폭발 피해 범위·뒤집힌 몸체 접촉 범위 배수. */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="0.1")) float CarrierMineScale = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Deployment") TSubclassOf<ATerSilkTrapSpider> SpiderClass;
	/** 지뢰가 떨어지는 바깥 반경(30m). */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="1", Units="cm")) float MineScatterOuterRadius = 3000.0f;
	/** 몸체와 다리의 보폭을 비워 두는 안쪽 반경. */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="0", Units="cm")) float MineScatterInnerRadius = 650.0f;
	/** 첫 조우 살포에서 오류 베티(처음부터 붉게 달아 있고, 쳐내면 오래 버티며 밀 수 있는 기믹 지뢰)로 만들 수. 나머지는 정상 베티. */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment|ErrorBetty", meta=(ClampMin="0")) int32 ErrorBettyCount = 3;
	/** 비상 상태(두 앞다리 없이 그로기에서 다시 선 뒤): 이 간격마다 근접 거미를 머리 양옆에서 낮게 쏜다(웨이브마다 좌우를 바꾼다). 일반 지뢰 살포는 쉰다. */
	UPROPERTY(EditAnywhere, Category="MULE|Emergency", meta=(ClampMin="0.1", Units="s")) float EmergencySpiderInterval = 1.0f;
	/** 한 번에 쏘는 최대 수(좌우 사출구를 번갈아 사용). 살아 있는 비상 거미가 EmergencySpiderMaxAlive를 넘지 않게 모자란 만큼만 쏜다. */
	UPROPERTY(EditAnywhere, Category="MULE|Emergency", meta=(ClampMin="0", ClampMax="32")) int32 EmergencySpiderCount = 2;
	UPROPERTY(EditAnywhere, Category="MULE|Emergency", meta=(ClampMin="0", ClampMax="32")) int32 EmergencySpiderMaxAlive = 6;
	/** 옆쪽 거미가 떨어지는 거리(몸 중심에서 옆으로). */
	UPROPERTY(EditAnywhere, Category="MULE|Emergency", meta=(ClampMin="0", Units="cm")) float EmergencySideDistance = 450.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Emergency") FLinearColor EmergencyLightColor = FLinearColor(1.0f, 0.04f, 0.02f);
	UPROPERTY(EditAnywhere, Category="MULE|Emergency", meta=(ClampMin="0")) float EmergencyLightIntensity = 60000.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Emergency", meta=(ClampMin="0", Units="cm")) float EmergencyLightRadius = 1500.0f;
	/** 한 번 밝아졌다 꺼지는 주기. */
	UPROPERTY(EditAnywhere, Category="MULE|Emergency", meta=(ClampMin="0.1", Units="s")) float EmergencyLightPeriod = 1.6f;
	/** 절뚝임: 다 걸을 때 1초당 걸음 주기, 기우뚱 각도, 아픈 쪽을 디딜 때 내려앉는 깊이. */
	UPROPERTY(EditAnywhere, Category="MULE|Emergency", meta=(ClampMin="0")) float LimpCycleRate = 1.1f;
	UPROPERTY(EditAnywhere, Category="MULE|Emergency", meta=(Units="deg")) float LimpRollDegrees = 2.8f;
	UPROPERTY(EditAnywhere, Category="MULE|Emergency", meta=(ClampMin="0", Units="cm")) float LimpDip = 8.0f;
	/** 비상 자세에서 발은 디딘 채 몸통의 로컬 위쪽으로 들어 올리는 거리. 일어서기의 끝 자세에도 적용한다. */
	UPROPERTY(EditAnywhere, Category="MULE|Emergency", meta=(ClampMin="0", Units="cm")) float EmergencyBodyLift = 25.0f;
	/** 오류 베티로 만들 첫 살포의 사출 순서(0부터). 비우면 MULE에서 본 방향이 서로 가장 다른 착지점을 고른다. 범위 밖·중복은 무시. */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment|ErrorBetty") TArray<int32> ErrorBettyIndices;
	/** 오류 베티 중 사출구에 걸려 구르며 날아가는 것(오류 베티 안의 순번, -1이면 없음). */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment|ErrorBetty", meta=(ClampMin="-1")) int32 TumblingErrorBetty = 0;
	/** 구르는 베티의 정속 회전 속도(사출 직후의 튕김이 지난 뒤). */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment|ErrorBetty", meta=(ClampMin="0", Units="deg/s")) float TumbleSpeed = 540.0f;
	/** 사출구에 걸려 튕기는 순간 회전이 정속보다 더 붙는 정도(첫 프레임 = 정속 × (1 + 이 값)). */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment|ErrorBetty", meta=(ClampMin="0")) float TumbleKick = 2.0f;
	/** 튕김이 정속으로 가라앉는 시간 상수. */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment|ErrorBetty", meta=(ClampMin="0.01", Units="s")) float TumbleKickTime = 0.06f;
	/** 걸려 튕긴 궤적: 착지점을 MULE 기준 이 각도만큼 틀고 거리·포물선 높이·비행 시간을 줄인다. */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment|ErrorBetty", meta=(ClampMin="0", ClampMax="90", Units="deg")) float TumbleDeflectYaw = 14.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Deployment|ErrorBetty", meta=(ClampMin="0.1", ClampMax="1.5")) float TumbleDistanceScale = 0.85f;
	UPROPERTY(EditAnywhere, Category="MULE|Deployment|ErrorBetty", meta=(ClampMin="0.1", ClampMax="2")) float TumbleArcScale = 0.7f;
	UPROPERTY(EditAnywhere, Category="MULE|Deployment|ErrorBetty", meta=(ClampMin="0.1", ClampMax="2")) float TumbleDurationScale = 0.9f;
	UPROPERTY(EditAnywhere, Category="MULE|Movement", meta=(ClampMin="0")) float FollowSpeed = 120.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Movement", meta=(ClampMin="100")) float FollowStopDistance = 400.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Movement", meta=(ClampMin="1")) float TurnSpeed = 40.0f;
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
	/** 플레이어를 처음 인지하는 거리. 한 번 인지한 뒤에는 거리와 상관없이 계속 따라간다. */
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="0")) float AggroRadius = 2000.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="0")) float FirstLaunchDelay = 1.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Deployment", meta=(ClampMin="0")) float DeploymentCooldown = 10.0f;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Effects") TObjectPtr<UNiagaraSystem> ExplosionFX;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Effects") TObjectPtr<UNiagaraSystem> LegBreakFX;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Effects") TObjectPtr<UNiagaraSystem> LegDamageSparkFX;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Effects") TObjectPtr<UNiagaraSystem> LegDamageSmokeFX;
	/** 장갑이 66% 아래일 때 앞다리 관절에서 튀는 스파크·연기의 크기. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Effects", meta=(ClampMin="0")) float LegDamageFXScale = 0.9f;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Effects") TObjectPtr<UNiagaraSystem> RiseSteamFX;
	UPROPERTY(EditAnywhere, Category="MULE|Effects", meta=(ClampMin="0.1")) float DeathLifeSpan = 3.0f;
	/** Distortion ring around the MULE's own blasts: the air pulls in, then is shoved outward. Null material disables it. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Effects|Shockwave") TObjectPtr<UMaterialInterface> BlastShockwaveMaterial;
	UPROPERTY(EditAnywhere, Category="MULE|Effects|Shockwave") FTerMuleShockwaveSettings BlastShockwave;
	/** Shockwave size for a power-down death blast relative to the execution finale blast. */
	UPROPERTY(EditAnywhere, Category="MULE|Effects|Shockwave", meta=(ClampMin="0")) float DeathShockwaveScale = 0.45f;
	/** 끄면 상호작용 키(F)와 점프 공격 어느 쪽으로도 처형에 들어가지 않는다. */
	UPROPERTY(EditAnywhere, Category="MULE|Execution") bool bExecutionEnabled = false;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TSubclassOf<UTerGameplayAbility_Execution> ExecutionAbilityClass;
	/** 정면 우측에서 몸체로 뛰어올라 붙는 동작. Land 섹션 시작이 몸체에 올라서는 순간이다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionClimbMontage;
	/** 날뛰는 몸체를 붙잡고 중심을 잡는 반복 동작. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionClingMontage;
	/** 머리 위에서 마구 베는 3연타. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionSlashMontage;
	/** 양팔을 벌린 백플립. Land 섹션 시작이 땅에 닿는 순간이다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionBackflipMontage;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionCallMontage;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionRipMontage;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionHackMontage;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TObjectPtr<UAnimMontage> ExecutionHackDefenseMontage;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TSubclassOf<UAnimInstance> ExecutionAnimClass;
	/** Ter.Camera.Profile.Execution.* 샷을 가진 RideShot 카메라 모드. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TSubclassOf<UTerCameraMode> ExecutionCameraMode;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TSubclassOf<UCameraShakeBase> ExecutionLightShake;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TSubclassOf<UCameraShakeBase> ExecutionHeavyShake;
	/** Shake when the MULE blows up at the end of the execution. None by default: the blast reads through the shockwave instead. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") TSubclassOf<UCameraShakeBase> ExecutionFinaleShake;
	/** 처형 카메라 컷·셰이크 큐(비트 + 오프셋). 셰이크는 위 Light/Heavy 클래스를 ShakeScale만큼 재생하며 0이면 끈다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution|Camera") TArray<FTerExecutionCameraCue> ExecutionCameraCues;
	/** 매달리는 자리: 이 뼈 위치에서 액터 기준(X 앞, Y 오른쪽, Z 위) 오프셋, 액터 정면을 본다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") FName ExecutionMountBone = TEXT("Body_008");
	UPROPERTY(EditAnywhere, Category="MULE|Execution", meta=(Units="cm")) FVector ExecutionMountOffset = FVector(-30, 45, 150);
	/** 마구 베는 자리: 머리 위, 몸체 쪽(뒤)을 본다. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Execution") FName ExecutionSlashBone = TEXT("Head");
	UPROPERTY(EditAnywhere, Category="MULE|Execution", meta=(Units="cm")) FVector ExecutionSlashOffset = FVector(0, 0, 140);
	/** Mesh socket: stores the seat and heading independently of the pose at interaction time. */
	UPROPERTY(EditAnywhere, Category="MULE|Execution") FName ExecutionSeatSocket = TEXT("MuleExecutionSeat");
	/** 앞을 들어 날뛸 때의 몸 피치(+면 앞이 들린다)와 다시 고꾸라질 때의 피치. */
	UPROPERTY(EditAnywhere, Category="MULE|Execution", meta=(Units="deg")) float ExecutionBuckPitch = 28.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Execution", meta=(Units="deg")) float ExecutionSlamPitch = -32.0f;
	/** 처형 폭발로 나뉜 덩어리가 남아 있는 시간. */
	UPROPERTY(EditAnywhere, Category="MULE|Execution", meta=(ClampMin="0.1")) float ExecutionWreckLifeSpan = 8.0f;
	/** 처형 폭발 때 연기 꼬리를 달고 멀리 날아가는 작은 부품. */
	UPROPERTY(EditAnywhere, Category="MULE|Execution") FTerMuleFlyingPartSettings FlyingParts;
	/** 마지막 폭발에서 따로 날린 부품(테스트·디버그용). */
	TArray<TWeakObjectPtr<AStaticMeshActor>> LaunchedFlyingParts;
	/** 앞다리 둘이 부서져 엎드린 뒤 다시 일어나기 시작할 때까지(처형 가능 시간 포함). */
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(ClampMin="1.2", Units="s")) float GroggyDuration = 3.0f;
	/** 앞다리 둘이 부서지는 순간 앞다리를 들고 뒤로 휘청이는 시간과 크기. 그 뒤 앞으로 고꾸라진다(그로기·처형 시점은 이만큼 뒤로 밀린다). */
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(ClampMin="0", Units="s")) float RearDuration = 0.9f;
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(Units="deg")) float RearPitch = 24.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(ClampMin="0", Units="cm")) float RearShift = 70.0f;
	/** 지뢰를 밟아 앞다리 부품이 처음 터져 나갈 때(부러지지 않은 착지) 두 앞발을 들어 올리는 시간과 내려놓는 시간. 그동안 제자리에 선다. */
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(ClampMin="0.05", Units="s")) float LegDamageFlinchRaiseTime = 1.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(ClampMin="0.05", Units="s")) float LegDamageFlinchLowerTime = 0.39f;
	/** 앞발을 드는 높이(1 = 앞발 찍기와 같은 높이, 최대 2). */
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(ClampMin="0", ClampMax="2")) float LegDamageFlinchLift = 1.3f;
	/** 부서진 앞다리(그루터기)로 다시 일어나는 시간. */
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(ClampMin="0.2", Units="s")) float RecoverDuration = 1.6f;
	/** 그루터기로 선 자세: 앞으로 숙이는 각도와 몸을 낮추는 높이. */
	UPROPERTY(EditAnywhere, Category="MULE|Groggy", meta=(Units="deg")) float BrokenStancePitch = -5.6f;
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
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="MULE|Death") TObjectPtr<UNiagaraSystem> GroundImpactFX;
	/** 시체의 머리에서 기어 나오는 거미 수와 시점(서서 사망 기준; 그로기 사망은 GroggySpiderDelay), 간격, 기어 내려오는 속도. */
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0", ClampMax="8")) int32 CorpseSpiderCount = 0;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0", Units="s")) float CorpseSpiderDelay = 3.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0", Units="s")) float CorpseSpiderInterval = 0.5f;
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="10", Units="cm/s")) float CorpseSpiderCrawlSpeed = 260.0f;
	/** 죽은 뒤 남은 지뢰가 하나씩 터지는 평균 간격(±50%). 서로 반대편을 번갈아 터진다. */
	UPROPERTY(EditAnywhere, Category="MULE|Death", meta=(ClampMin="0.01", Units="s")) float CorpseMineDetonationInterval = 0.12f;
	/** 점프 내려찍기를 시작하는 플레이어 거리(수평)와 재사용 대기시간. 앞다리가 하나라도 부서지면 쓰지 않는다. */
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0", Units="cm")) float SlamMinDistance = 550.0f;
	/** 착지할 때 대상 앞에 남기는 간격을 제외한 실제 최대 수평 이동 거리. */
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0", Units="cm")) float SlamMaxDistance = 1300.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0", Units="s")) float SlamCooldown = 7.0f;
	/** 네 다리로 몸을 낮추는 예비 동작 시간과 깊이. */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Slam") TObjectPtr<UAnimSequence> JumpAttackAnimation;
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0.1", Units="s")) float SlamCrouchTime = 1.15f;
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0", Units="cm")) float SlamCrouchDrop = 90.0f;
	/** 체공 시간과 포물선 정점 높이. */
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0.2", Units="s")) float SlamAirTime = 0.8f;
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0", Units="cm")) float SlamApexHeight = 615.0f;
	/** 체공 높이. 가로축 0은 이륙, 0.5는 정점, 1은 착지. 세로축 1은 SlamApexHeight. */
	UPROPERTY(EditAnywhere, Category="MULE|Slam") FRuntimeFloatCurve SlamHeightCurve;
	/** 체공 중 몸체 기울기의 진행도. 클수록 정점 부근에서 기울기가 천천히 변한다. */
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0", ClampMax="0.95")) float SlamHangStrength = 0.62f;
	/** 착지 후 몸이 눌렸다가 돌아오는 시간과 깊이. */
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0.1", Units="s")) float SlamRecoverTime = 1.2f;
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0", Units="cm")) float SlamLandDrop = 90.0f;
	/** 착지 회복이 끝난 뒤 이 시간 동안은 플레이어 쪽으로 천천히(SlamSettleTurnSpeed) 다리로만 돌아선다(몸통을 먼저 비틀지 않는다). */
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0", Units="s")) float SlamSettleTime = 1.5f;
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="1", Units="deg/s")) float SlamSettleTurnSpeed = 30.0f;
	/** 착지 지점 주변 피해 범위(수평)와 피해. 흙 폭발은 GroundImpactFX를 쓴다. */
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0", Units="cm")) float SlamRadius = 380.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0")) float SlamDamage = 60.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0")) float SlamPoiseDamage = 60.0f;
	/** 착지할 때 네 발이 닿은 자리마다 터지는 흙폭발(지면 파괴 GroundImpactFX와 함께 재생)과 각각의 크기. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="MULE|Slam") TObjectPtr<UNiagaraSystem> SlamFootDustFX;
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0")) float SlamFootImpactScale = 1.6f;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Stomp") TSubclassOf<UCameraShakeBase> HeavyPlantImpactShake;
	/** 헤비 플랜트: 두 앞발이 땅에서 떨어진 뒤 정점까지 대상 쪽으로 뒷발을 축으로 돌아서는 속도. */
	UPROPERTY(EditAnywhere, Category="MULE|HeavyPlant", meta=(ClampMin="0", Units="deg/s")) float HeavyPlantTurnSpeed = 110.0f;
	/** 공격 시작 방향 기준으로 좌우 최대 몇 도까지 따라 도는지. */
	UPROPERTY(EditAnywhere, Category="MULE|HeavyPlant", meta=(ClampMin="0", ClampMax="180", Units="deg")) float HeavyPlantMaxTurn = 60.0f;
	/** 앞발이 아직 지면을 박차는 동안 미리 트는 최대 각도. 앞다리가 비틀리므로 작게 둔다. */
	UPROPERTY(EditAnywhere, Category="MULE|HeavyPlant", meta=(ClampMin="0", ClampMax="15", Units="deg")) float HeavyPlantPushTurn = 4.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Slam", meta=(ClampMin="0")) float SlamFootDustScale = 1.0f;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Bulldozer|Soil") TObjectPtr<UNiagaraSystem> BulldozerLandingDust;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Bulldozer|Soil") TObjectPtr<UNiagaraSystem> BulldozerSoilLoop;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Bulldozer|Soil") TObjectPtr<UNiagaraSystem> BulldozerSoilBurst;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Bulldozer|Soil") TObjectPtr<UStaticMesh> BulldozerSoilHeap;
	UPROPERTY(EditAnywhere, Category="MULE|Slam") FName SlamHitId = TEXT("MuleSlam");
	/** 근접 앞발 내려찍기: 실제 앞발 타격 영역 안의 정면 대상에게 두 앞발을 들었다가 찍는다. */
	UPROPERTY(EditAnywhere, Category="MULE|Stomp", meta=(ClampMin="0.05", Units="s")) float StompRaiseTime = 0.8f;
	UPROPERTY(EditAnywhere, Category="MULE|Stomp", meta=(ClampMin="0.05", Units="s")) float StompStrikeTime = 0.15f;
	UPROPERTY(EditAnywhere, Category="MULE|Stomp", meta=(ClampMin="0.05", Units="s")) float StompRecoverTime = 0.8f;
	UPROPERTY(EditAnywhere, Category="MULE|Stomp", meta=(ClampMin="0", Units="s")) float StompCooldown = 4.0f;
	/** 두 앞발끝을 잇는 선에서 이 거리(수평) 안의 대상이 맞는다. */
	/** Impact radius around each front foot in the closed stance. */
	UPROPERTY(EditAnywhere, Category="MULE|Stomp", meta=(ClampMin="0", Units="cm")) float StompRadius = 125.0f;
	/** 각 앞발 타격 영역을 몸통 쪽(뒤)으로 이만큼 늘려, 몸에 붙은 대상도 맞게 한다. */
	UPROPERTY(EditAnywhere, Category="MULE|Stomp", meta=(ClampMin="0", Units="cm")) float StompBodyReach = 180.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Stomp", meta=(ClampMin="0")) float StompDamage = 30.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Stomp", meta=(ClampMin="0")) float StompPoiseDamage = 30.0f;
	/** 앞발을 들 때 가슴을 드는 각도. */
	UPROPERTY(EditAnywhere, Category="MULE|Stomp", meta=(Units="deg")) float StompRaisePitch = 14.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Stomp") FName StompHitId = TEXT("MuleStomp");
	/** 전용 앞다리 모으기 → 내려찍기 → 지면 돌진 → 회복. */
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0.05", Units="s")) float BulldozerGatherTime = 0.46f;
	/** 불도저: 앞발을 들어 올린 뒤 착지 직전까지 뒷발을 축으로 대상 쪽으로 도는 최고 속도와, 시작 방향 기준 좌우 최대 각도. */
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0", Units="deg/s")) float BulldozerTurnSpeed = 110.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0", ClampMax="180", Units="deg")) float BulldozerMaxTurn = 60.0f;
	/** 앞발이 아직 지면을 박차는 동안 미리 트는 최대 각도. 앞다리가 비틀리므로 작게 둔다. */
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0", ClampMax="15", Units="deg")) float BulldozerPushTurn = 4.0f;
	/** 콤보 스톰프 3타(오른발 헤비): 대상 쪽으로 내딛는 최대 거리. */
	UPROPERTY(EditAnywhere, Category="MULE|Combo", meta=(ClampMin="0", Units="cm")) float ComboStepAdvance = 100.0f;
	/**
	 * 후려치기·콤보 타격 걸음의 최대 회전. 디딘 앞발이 회전 바깥쪽이면(왼발을 딛고 시계, 오른발을 딛고 반시계) 뒷다리를 축으로
	 * Outside만큼, 안쪽이면 디딘 앞발 뒤 StrikeStepPivotBack 지점을 축으로 Inside만큼 돈다.
	 */
	UPROPERTY(EditAnywhere, Category="MULE|Combo", meta=(ClampMin="0", ClampMax="90", Units="deg")) float StrikeStepTurnOutside = 30.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Combo", meta=(ClampMin="0", ClampMax="90", Units="deg")) float StrikeStepTurnInside = 10.0f;
	/** 안쪽 회전의 축을 디딘 앞발에서 이만큼 뒤로 당긴다. 200cm부터 디딘 앞발이 다리가 닿는 범위를 벗어나기 시작한다. */
	UPROPERTY(EditAnywhere, Category="MULE|Combo", meta=(ClampMin="0", Units="cm")) float StrikeStepPivotBack = 150.0f;
	/** 후려치기 2연타와 콤보 스톰프 초반 2연타: 한 타마다 대상 쪽으로 내딛는 최대 거리. 대상이 이미 닿는 거리면 덜 내딛는다. */
	UPROPERTY(EditAnywhere, Category="MULE|Sweep", meta=(ClampMin="0", Units="cm")) float SweepStepAdvance = 100.0f;
	/** 왼다리 후리기 자세부터 뛰어들기 직전까지 디딘 오른 앞발을 축으로 도는 최고 속도와 최대 각도. 뒷발이 한 발씩 따라 디딜 수 있는 속도로 둔다. */
	UPROPERTY(EditAnywhere, Category="MULE|Sweep", meta=(ClampMin="0", Units="deg/s")) float SweepTurnSpeed = 25.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Sweep", meta=(ClampMin="0", ClampMax="180", Units="deg")) float SweepMaxTurn = 60.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0.05", Units="s")) float BulldozerWindupTime = 0.75f;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0.05", Units="s")) float BulldozerPushTime = 0.58f;
	/** Delay only the front-foot release; body rise and impact timing stay unchanged. */
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0", Units="s")) float BulldozerFootReleaseDelay = 0.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0.05", Units="s")) float BulldozerStrikeTime = 0.12f;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0.05", Units="s")) float BulldozerHoldTime;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0.05", Units="s")) float BulldozerDashTime = 0.55f;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0", Units="cm")) float BulldozerDashDistance = 650.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0", Units="s")) float BulldozerCooldown = 10.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0.05", Units="s")) float BulldozerRecoverTime = 2.2f;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0")) float BulldozerDamage = 60.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0")) float BulldozerPoiseDamage = 60.0f;
	UPROPERTY(EditAnywhere, Category="MULE|Bulldozer", meta=(ClampMin="0", Units="cm")) float BulldozerRadius = 100.0f;
	/** 점프·근접 내려찍기 예비 동작 동안 머리 정면에 켜지는 사전 알림(NS_DroneStrafeWarning을 로컬 공간으로 바꾼 MULE 전용 NS_MuleAttackWarning: 몸이 움직여도 불빛이 따라간다). */
	UPROPERTY(EditDefaultsOnly, Category="MULE|Warning") TObjectPtr<UNiagaraSystem> AttackWarningFX;
	/** 알림이 켜지는 자리(액터 기준, 기준 포즈). 배열 순서대로 AttackWarningInterval마다 하나씩 켜져 각각 한 번 번쩍이고 꺼진다. 뷰포트에서 끌어 옮길 수 있다. */
	UPROPERTY(EditAnywhere, Category="MULE|Warning", meta=(MakeEditWidget)) TArray<FVector> AttackWarningPoints;
	/** 예비 동작이 시작된 뒤 1번 알림이 켜지기까지의 시간. 기본값은 가장 짧은 예비 동작(내려찍기 0.8초) 안에 줄기가 다 끝나게 맞췄다. */
	UPROPERTY(EditAnywhere, Category="MULE|Warning", meta=(ClampMin="0", Units="s")) float AttackWarningDelay = 0.3f;
	UPROPERTY(EditAnywhere, Category="MULE|Warning", meta=(ClampMin="0", Units="s")) float AttackWarningInterval = 0.03f;
	UPROPERTY(EditAnywhere, Category="MULE|Warning", meta=(ClampMin="0.01")) float AttackWarningPlayRate = 3.75f;
	UPROPERTY(EditAnywhere, Category="MULE|Warning", meta=(ClampMin="0")) float AttackWarningScale = 1.5f;

	UFUNCTION(BlueprintImplementableEvent, Category="MULE|Combat") void OnLegArmorBroken(FName LegId);
	UFUNCTION(BlueprintImplementableEvent, Category="MULE|Combat") void OnMuleDestroyed();
	UFUNCTION(BlueprintImplementableEvent, Category="MULE|Combat") void OnMuleDowned();
	/** Kills the downed MULE immediately (no execution presentation). */
	UFUNCTION(BlueprintCallable, Category="MULE|Combat") void FinishExecution();
	UFUNCTION() void MapRig(UControlRigComponent* Component);
	UFUNCTION() void UpdateRigPresentation(UControlRigComponent* Component);

private:
	friend class UTerMuleControlRigComponent;

	virtual void SetPendingDrop(const FTerPendingDrop& Drop) override;
	virtual FTerPendingDrop ConsumePendingDrop() override;

	UPROPERTY(Transient)
	FTerPendingDrop PendingDrop;

	FTransform GetBulldozerSurfaceBody(const FVector& Pose) const;
	/** bExecutionFinale: 처형 마무리. 메시를 머리·다리 넷·몸체 여섯 덩어리로 나눠 날린다. */
	void DestroyMule(bool bExecutionFinale = false, bool bPlayerKill = false);
	/** ExecutionDebris 덩어리를 지금 자세 그대로 용접 덩어리로 날린다. OnlyEntry가 있으면 그 덩어리만.
	 *  bLaunchFlyingParts: 작은 부품 FlyingParts.Count개를 떼어 연기 꼬리와 함께 따로 멀리 날린다. */
	void SpawnWreckChunks(FName OnlyEntry = NAME_None, bool bLaunchFlyingParts = false);
	/** 기존 사망 처리 뒤 전원이 꺼지듯 주저앉아 시체로 남고, 거미가 기어 나온다. */
	void BeginPowerDown();
	void UpdateCorpse(float DeltaSeconds);
	void SpawnCorpseSpider(int32 Index);
	bool IsInEmergency() const;
	void UpdateEmergency(float DeltaSeconds);
	void LaunchEmergencySpiders();
	void BeginEscape();
	FVector GetPosedFootContact(int32 Index) const;
	void UpdateEmergencyFrontBlock();
	bool AdvanceEscapeClock();
	void UpdateEscapeMovement(APawn& Player, float DeltaSeconds);
	void PickEscapeGoal(const APawn& Player);
	void CheckRearKickContact(UControlRigComponent& Component);
	void DropEscapeNux(int32 Amount);
	void DetonateNextCorpseMine();

	void SpawnPartDebris(const FTerMuleLegDebris& Part, const FVector& Origin, const FVector& Away, const FVector& Velocity) const;
	void SpawnExecutionFX(UNiagaraSystem* System, const FVector& Location, float Scale, float WidthScale = 1.0f,
		const FRotator& Rotation = FRotator::ZeroRotator);
	void SpawnGroundDebris(const FVector& Surface, const FVector& Normal, const FVector& Direction, float Strength);
	void ApplyExecutionPose(double& Pitch, double& Roll, FVector& Offset, float DeltaSeconds);
	void EnterDownedState();
	void CheckBrokenLegs(const FHitResult* Hit);
	void ApplyArmorBreakCheatHealth();
	/** bDamageStage: 장갑 탈락(LegDamageDebris), 아니면 다리 파괴(LegDebris)의 파편과 반응. */
	void PresentLegBreak(int32 LegIndex, const FHitResult* Hit, bool bDamageStage = false);
	void UpdateLegDamageFX(float DeltaSeconds);
	bool IsDeployingArmorSpiders() const { return ArmorSpidersRemaining > 0 || !ArmorSpidersDescending.IsEmpty(); }
	void UpdateArmorSpiderDeployment(float DeltaSeconds);
	void SeatArmorSpiders();
	void StartArmorSpiderDescent(int32 Index);
	void StopArmorSpiderDeployment();
	void TriggerImpactMines(TConstArrayView<FVector> Contacts, double Radius, int32 SingleLeg = 0);
	bool TryCrushImpactMine(ATerSilkTrapBouncingBetty* Betty, TConstArrayView<FVector> Contacts, double Radius, int32 SingleLeg);
	/** World-space toes in perimeter order (FL, FR, BR, BL) at jump contact. */
	bool GetLandingFootprint(FVector (&OutFeet)[4]) const;
	TConstArrayView<FVector> GetBakedJumpContacts() const;
	void BeginStomp(AActor* Target);
	void BeginHeavyPlant(AActor* Target);
	/**
	 * Turns the MULE toward the target about a planted world Pivot. Eases in and out under PeakSpeed * SpeedScale
	 * and stays within MaxTurn of the attack's starting yaw.
	 */
	void UpdateMeleeAim(float DeltaSeconds, double SpeedScale, double MaxTurn, double PeakSpeed, const FVector& Pivot);
	/** World midpoint of the hind feet at their rest stance under the body. */
	FVector GetRestHindMidpoint() const;
	void BeginComboStomp(AActor* Target);
	void CacheStompContacts();
	/** Write the world strike contacts into the rig in its current frame, so planted front feet stay put as the body moves. */
	void PushComboContactsToRig();
	/** Plan and apply one flurry beat's step toward the target: move the striking contact, then carry the body over it. */
	void UpdateSweepStep(int32 Beat, double Previous);
	/**
	 * Step one strike from Lift to Impact: turn toward the target and advance at most MaxAdvance, landing the Side foot at its
	 * spot under the stepped body. A turn away from the other, planted front foot pivots about the hind legs up to
	 * StrikeStepTurnOutside; a turn toward it pivots just behind that foot up to StrikeStepTurnInside.
	 */
	void UpdateStrikeStep(double Lift, double Impact, int32 Side, double Previous, double MaxAdvance);
	/** The strike step's start pose turned by Yaw about its planted pivot, before any advance. */
	FTransform GetSweepStepPose(double Yaw) const;
	void ComboStompImpact(int32 Beat);
	void BeginStompSweep(AActor* Target);
	UFUNCTION() void CheckSweepContacts(UControlRigComponent* Component);
	void SweepGroundImpact(FVector Contact, bool bHull, const FVector* PerimeterContact = nullptr);
	void DispatchSweepHit(AActor* Target, const FVector& Contact, FName HitId, bool bWeak);
	bool IsBulldozerPhase() const;
	void BeginBulldozer(AActor* Target);
	void UpdateBulldozer(float DeltaSeconds);
	void UpdateBulldozerBlock(double Expansion);
	void BulldozerImpact();
	/** A positive duration starts the localized push shake. Zero stops this MULE's shake. */
	UFUNCTION(NetMulticast, Reliable) void MulticastSetBulldozerRumble(float Duration);
	void UpdateBulldozerSoil(const FVector (&PreviousPlates)[2], const FVector (&Plates)[2], double Before, double After, bool bLanding);
	void UpdateBulldozerRidge(const FHitResult& Floor, double Width, double Growth);
	void FinishBulldozerSoil();
	TWeakObjectPtr<AStaticMeshActor> SoilRidge;
	TWeakObjectPtr<UNiagaraComponent> SoilLoops[2];
	void GetBulldozerFootprint(FVector (&Feet)[2], double DashProgress = 0.0) const;
	bool IsInBulldozerReach(const FVector& Location) const;
	FTerCombatHitDispatchParams MakeBulldozerHit(AActor* Target, const FVector& Ground, bool bDash) const;
	void UpdateBulldozerDash(float DeltaSeconds);
	bool IsFlinching() const { return LegDamageFlinchElapsed >= 0.0f; }
	/** 머리 정면 사전 알림: 예비 동작을 시작할 때 켜기 시작하고, 끝나거나 취소되면 모두 끈다. */
	void StartAttackWarning();
	void UpdateAttackWarning(float DeltaSeconds);
	void StopAttackWarning();
	/** AttackWarningPoints마다 Head 본에 붙은 알림 컴포넌트를 한 번 만든다. */
	void EnsureAttackWarningComponents();
	/** 앞발이 땅을 찍은 순간: 두 앞발 자리의 흙폭발, 대상 피격, 앞발 아래 지뢰. */
	void StompImpact();
	void PlayGroundImpactShake(const FVector& Ground) const;
	/** The two front toe contacts in the fully closed stomp stance. */
	void GetStompFootprint(FVector (&Feet)[2], bool bHeavyPlant = false) const;
	bool IsInStompFootReach(const FVector& Location, const FVector& Foot, double Radius) const;
	bool IsInStompFootprint(const FVector& Location, const FVector (&Feet)[2]) const;
	bool IsInStompReach(const FVector& Location, bool bHeavyPlant = false) const;
	FTerCombatHitDispatchParams MakeStompHit(AActor* Target, const FVector& Ground) const;
	void UpdateRigBrokenLegs();
	bool FindLandingLocation(const FVector& Desired, FVector& OutLocation, FVector* OutFloorNormal = nullptr) const;
	ATerSilkTrap* SpawnTrap(TSubclassOf<ATerSilkTrap> Class, const FVector& LandingLocation, bool bFoldAndSpin = false, int32 EscapePortSide = 0);
	void LaunchMines();
	void ReleasePendingMines(float Elapsed);
	/** 첫 살포의 착지점에서 오류 베티와 구르는 베티를 고르고, 구르는 베티의 착지점을 튕긴 궤적으로 바꾼다. */
	void SelectErrorBetties(bool bAllowTumble);
	bool HasArmorLeft() const;
	/** 첫 살포 뒤 오류 베티가 모두 소모·소멸됐고 장갑이 남아 있으면 지뢰를 리필한다. */
	bool ShouldRefillMines() const;
	void LaunchSpiders();
	void UpdateDeployment(float DeltaSeconds);
	/** Target에게 점프 내려찍기를 시작한다(웅크림부터). 조건은 부르는 쪽이 확인한다. */
	void BeginSlam(AActor* Target);
	float SetJumpPlaybackTime(float Elapsed);
	void StopJumpPlayback();
	FVector GetJumpTravelTo(const AActor& Target, const FVector& Heading) const;
	FVector GetSlamImpactDirection() const;
	bool IsInJumpImpactReach(const FVector& Location) const;
	void UpdateSlam(float DeltaSeconds);
	void FinishAttack();
	void LandSlam(float RecoveryElapsed = 0.0f);
	void SpawnJumpContactEffects(double Before, double Now);
	void StampGroundCrater(const FVector& Point, const FVector& Normal, double Extent, bool bHeavy, double Roll = 0.0);
	void StampFrontCrater(const FVector& Point, double Extent);
	void BeginGroundScrape(const FVector& Start, const FVector& Direction, const FSphere& Elbow, const FSphere& Tip);
	void ExtendGroundScrape(const FVector& End, bool bLast);
	void StampGroundScrapeEdge(const FVector& Center, const FVector& Direction, bool bTrailing);
	UFUNCTION(NetMulticast, Reliable) void MulticastGroundDecal(UMaterialInterface* Material, FVector_NetQuantize10 Point,
		FRotator Rotation, FVector_NetQuantize10 HalfSize, uint8 Layer, float ScrapeStart = 0.f, float ScrapeEnd = 0.f, bool bLast = false);
	/** 진행 중인 내려찍기를 그만두고 지면 상태로 돌린다. 공중이면 바로 아래 바닥에 내려놓는다. */
	void CancelSlam();
	/** 장갑이 터지는 반응에 맞춰 공격을 캔슬하고 공격 대기시간을 새로 건다. */
	void CancelAttackForArmorBreak();
	/** 처형할 수 있는 때인지. 점프 공격은 엎드리기 시작하자마자, F는 다 엎드린 뒤부터이고, 둘 다 일어나는 중·다시 선 뒤에도 된다. */
	bool IsInExecutionWindow(bool bJumpEntry) const;
	static bool IsJumpAttackHitId(FName HitId);
	void StartPendingJumpExecution();
	/** 일어나는 중이거나 선 채로 처형되면 다시 엎드린 상태로 돌린다(처형 연출은 엎드린 몸을 기준으로 한다). */
	void PrepareExecutionCollapse();
	double GetSlamAirPoseProgress(double Alpha) const;
	void UpdateBodyPresentation(float DeltaSeconds);
	void UpdateSteam(float DeltaSeconds);
	bool CanEmitSteam() const;
	void EmitSteamOutlet(int32 OutletIndex);
	void PlaySteamSound(const FVector& Location);
	void BeginEngagement();
	void UpdateFacing(const FVector& Direction, float DeltaSeconds, bool bTranslating);
	bool UpdateNavigationFollow(const AActor* Target, double Distance);
	double GetStompApproachDistance() const;
	void StopNavigationFollow();
	bool HasLiveTraps();
	FVector GetMineLandingCandidate() const;
	TSet<FName> BrokenLegs;
	int32 BrokenLegMask = 0;
	/** 마지막 공격이 확정한 앞다리(0 왼쪽, 1 오른쪽). */
	int32 AttackAimLeg = INDEX_NONE;
	int32 ResolveAttackAimLeg(const AActor* Attacker, FVector* OutLocation = nullptr) const;
	/** 첫 손상(장갑 절반 이하)을 이미 보여 준 앞다리. */
	int32 DamagedLegMask = 0;
	int32 WarningLegMask = 0;
	float LegWarningCountdown[2] = {0.0f, 0.0f};
	TArray<TWeakObjectPtr<ATerSilkTrap>> LiveTraps;
	TArray<FVector> PendingMineLandings;
	int32 NextMineIndex = 0;
	/** 이번 살포에서 오류 베티로 만들 사출 순서와 그중 구르는 것. 첫 살포에만 채운다. */
	TArray<int32> PendingErrorBetties;
	int32 PendingTumbleBetty = INDEX_NONE;
	bool bErrorBettiesScattered = false;
	bool bMineRefillPending = false;
	bool bTurningWithLegs = false;
	FVector NavigationFollowGoal = FVector::ZeroVector;
	double NextNavigationFollowTime = 0.0;
	/** 이 시각까지는 착지 직후라 천천히 돌아선다. */
	double SlamSettleEndTime = 0.0;
	float BodyAimYaw = 0.0f;
	double NextDeploymentTime = 0.0;
	bool bEngaged = false;
	float WakeElapsed = 0.0f;
	uint16 RiseSteamMask = 0;
	float RiseSteamProgress[12] = {};
	float MotionSteamDelays[12] = {};
	float SteamPulseCooldown = 0.0f;
	double NextSteamSoundTime = 0.0;
	TWeakObjectPtr<class UAudioComponent> SteamVoice;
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
	/** 일어나는 중이나 선 채로 처형이 시작되면 그 자세에서 엎드린 자세로 잠깐 섞는다(음수면 섞지 않는 중). */
	FTransform ExecutionBlendFrom;
	float ExecutionBlendElapsed = -1.0f;
	/** 점프 공격이 맞아 다음 틱에 처형을 시작할 캐릭터(공격 판정 처리 중에 어빌리티를 끊지 않으려고 미룬다). */
	TWeakObjectPtr<ATerCharacter> PendingJumpExecutor;
	/** 점프 공격으로 처형을 시작하는 동안 정면·F 조건 없이 받아 줄 캐릭터. */
	TWeakObjectPtr<const AActor> JumpExecutionCharacter;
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
	int32 ArmorSpidersRemaining = 0;
	float ArmorSpiderDelay = 0.0f;
	TArray<TWeakObjectPtr<ATerSilkTrapSpider>, TInlineAllocator<3>> ArmorSpidersDescending;
	bool bFirstMineImpactRecorded = false;
	FTimerHandle FirstMineImpactTimer;
	double EscapeDeadline = -1.0;
	int32 EscapeDropCount = 0;
	bool bEscapeTimedOut = false;
	bool bExecutionCaughtEscape = false;
	FVector EscapeGoal = FVector::ZeroVector;
	double NextEscapeGoalTime = 0.0;
	double NextRearKickTime = 0.0;
	int32 RearKickLeg = INDEX_NONE;
	double RearKickElapsed = 0.0;
	double RearKickLateral = 0.0;
	double RearKickSampleTime = 0.0;
	int32 LastRearKickHit = INDEX_NONE;
	FVector PreviousRearToe = FVector::ZeroVector;
	bool bHasRearToe = false;
	FVector RearKickOffset = FVector::ZeroVector;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Attack Audio") TObjectPtr<USoundBase> WindupSound;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Attack Audio") TObjectPtr<USoundBase> DriveSound;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Attack Audio") TObjectPtr<USoundBase> StompSound;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Attack Audio") TObjectPtr<USoundBase> SlamSound;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Attack Audio") TObjectPtr<USoundBase> PushDirtSound;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Attack Audio") TObjectPtr<USoundBase> SlideDirtSound;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Attack Audio") TObjectPtr<USoundBase> JointMotionSound;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Attack Audio") TObjectPtr<USoundBase> SoilBurstSound;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Explosion Audio") TObjectPtr<USoundBase> ArmorBreakSound;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Explosion Audio") TObjectPtr<USoundBase> ChainBlastSound;
	UPROPERTY(EditDefaultsOnly, Category="MULE|Explosion Audio") TObjectPtr<USoundBase> FinalBlastSound;
	UFUNCTION(NetMulticast, Reliable)
	void MulticastBlastFX(UNiagaraSystem* System, USoundBase* Sound, FVector_NetQuantize10 Location, FRotator Rotation, float Scale);
	UFUNCTION(NetMulticast, Unreliable) void MulticastSoilBurst(FVector_NetQuantize10 Location);
	UFUNCTION(NetMulticast, Reliable)
	void MulticastJointStroke(ETerMuleMotorPattern Pattern, float Gain, float Duration, float SourceOffset);
	void StopJointStroke();
	FTimerHandle JointStopTimer;
	float LastSoilSoundTime = -1.0f;
	UPROPERTY() TObjectPtr<class UAudioComponent> JointVoice;
	TWeakObjectPtr<class UAudioComponent> AttackMotorVoice;
	TWeakObjectPtr<class UAudioComponent> AttackDragVoice;
	UFUNCTION(NetMulticast, Reliable) void MulticastAttackSound(USoundBase* Sound, FVector_NetQuantize10 Location);
	double NextEmergencySpiderTime = 0.0;
	float EmergencyElapsed = 0.0f;
	bool bEmergencyLightOn = false;
	double LimpPhase = 0.0;
	TArray<TWeakObjectPtr<ATerSilkTrapSpider>> EmergencySpiders;
	/** 이번 비상 상태에서 쏜 웨이브 수. 먼저 열리는 사출구를 웨이브마다 바꾼다. */
	int32 EmergencyWaveCount = 0;
	TArray<TWeakObjectPtr<ATerSilkTrap>> CorpseMinesToDetonate;
	FTimerHandle CorpseMineTimer;
	ETerMuleDeploymentPhase DeploymentPhase = ETerMuleDeploymentPhase::Idle;
	UPROPERTY(VisibleInstanceOnly, Category="MULE|Slam") ETerMuleSlamPhase SlamPhase = ETerMuleSlamPhase::None;
	UPROPERTY(Replicated) double JumpPlaybackStart = -1.0;
	bool bShowingJumpPose = false;
	bool bRestoreJumpRig = false;
	double JumpBodyReturnRemaining = 0.0;
	FTransform JumpExitBody = FTransform::Identity;
	float SlamElapsed = 0.0f;
	float SlamRiseFraction = 0.0f;
	double SlamAirApexAlpha = 0.5;
	double SlamTakeoffSpeed = 0.0;
	double SlamTravelFraction = 0.0;
	double SlamAimStartYaw = 0.0;
	double MeleeAimStartYaw = 0.0;
	double MeleeAimTurnRate = 0.0;
	double SlamFullRangeDrive = 0.0;
	double SlamAirBodyLift = 0.0;
	FVector SlamStart = FVector::ZeroVector;
	FVector SlamEnd = FVector::ZeroVector;
	// Mesh-space sole tips at first contact, shared by jump targeting and landing impacts.
	mutable TWeakObjectPtr<UAnimSequence> CachedJumpClip;
	mutable TWeakObjectPtr<const USkeletalMesh> CachedJumpMesh;
	mutable FVector CachedJumpContacts[4]{};
	TWeakObjectPtr<AActor> SlamTarget;
	double NextSlamTime = 0.0;
	double NextStompTime = 0.0;
	double AttackIdleUntil = 0.0;
	bool bStompFollowUpPending = false;
	bool bBulldozerDashHit = false;
	/** X: closure, Y: front-leg tuck, Z: -6..-7 recovery, -4..-5 impact, -2..-3 rebound, -1 grounded, 0..1 dash. */
	FVector RigBulldozerPose = FVector(0, 0, -1);
	double NextBulldozerTime = 0.0;
	FVector BulldozerDirection = FVector::ForwardVector;
	FTransform BulldozerSurface = FTransform::Identity;
	bool bMeleeLoopForCheat = false;
	bool bResetGaitOnLoopReturn = false;
	ETerMuleSlamPhase PreviewMeleeAttack = ETerMuleSlamPhase::BulldozerWindup;
	/** Next attack of the homing preview cycle, INDEX_NONE when the loop repeats PreviewMeleeAttack alone. */
	int32 HomingLoopStep = INDEX_NONE;
	FRotator SweepStartRotation = FRotator::ZeroRotator;
	double SweepSampleTime = 0.0;
	FVector SweepPreviousHead = FVector::ZeroVector;
	FVector SweepPreviousArmRelative[5] = {};
	bool bHasSweepArmSample = false;
	bool bSweepArmHit = false;
	FTerHeldParryAttackState SweepParry;
	ETerMuleSlamPhase LastMeleeAttack = ETerMuleSlamPhase::None;
	FVector ComboContacts[2] = {};
	FVector ComboFloorNormals[2] = {};
	// Each front strike contact relative to the actor as cached at the attack start, and the current flurry step's plan.
	FVector ComboContactLocal[2] = {};
	FTransform SweepStepStart = FTransform::Identity;
	FVector SweepStepPivot = FVector::ZeroVector;
	double SweepStepYaw = 0.0;
	double SweepStepDistance = 0.0;
	FVector SweepStepFrom = FVector::ZeroVector;
	FVector SweepStepTo = FVector::ZeroVector;
	UPROPERTY() TObjectPtr<UMaterialInterface> ComboCraterMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> ComboFinisherCraterMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> GroundScrapeMaterial;
	UPROPERTY() TObjectPtr<UMaterialInterface> GroundScrapeUnderlay;
	FVector GroundScrapeCursor = FVector::ZeroVector;
	double GroundScrapeHalfWidth = 0.0;
	double GroundScrapeDistance = 0.0;
	TWeakObjectPtr<AActor> BulldozerLoopTarget;
	FTransform BulldozerLoopStart = FTransform::Identity;
	UPROPERTY(Transient) TArray<TObjectPtr<UNiagaraComponent>> AttackWarningComponents;
	float AttackWarningElapsed = 0.0f;
	/** 이번 예비 동작에서 켜진 알림 수(-1이면 꺼져 있음). */
	int32 AttackWarningLit = -1;
	/** 첫 다리 손상으로 앞발을 들었다 내리는 경과 시간(음수면 하지 않는 중). */
	float LegDamageFlinchElapsed = -1.0f;
	/** 공중에서 앞다리 둘이 부서지면 착지한 뒤에 엎드린다. */
	bool bSlamPendingDown = false;
	/** 공중에서 네 다리를 벌리는 가중치(음수면 지면). */
	double RigLeapTuck = -1.0;
	/** 리그에 넘기는 앞발 들기(휘청일 때). */
	double RigFrontLift = 0.0;
	double RigStompClosure = 0.0;
	float PhaseElapsed = 0.0f;
	float PresentationTime = 0.0f;
	FTransform BodyPresentation;
	FVector LegBreakPushWorld = FVector::ZeroVector;
	float LegBreakReactionElapsed = 1.2f;
	UPROPERTY(VisibleInstanceOnly, Category="MULE|Execution") bool bExecutionActive = false;
	bool bEndingPlay = false;
	UNiagaraComponent* TrackMuleEffect(UNiagaraComponent* Effect);
	UFUNCTION() void OnMuleEffectFinished(UNiagaraComponent* Effect);
	UFUNCTION(NetMulticast, Reliable) void MulticastFadeDeathEffects();
	void UpdateDeathEffects();
	TSet<TWeakObjectPtr<UNiagaraComponent>> MuleEffects;
	FTimerHandle DeathEffectsTimer;
	double DeathEffectsStart = -1.0;
	ETerExecutionBeat ExecutionBeat = ETerExecutionBeat::Climb;
	float ExecutionBeatElapsed = 0.0f;
	float ExecutionPerformanceTime = 0.0f;
	float ExecutionResistance = 0.0f;
	double ExecutionBodyYaw = 0.0;
	bool bExecutionDetonating = false;
	/** 비트가 바뀐 순간의 자세(다음 곡선의 출발점). */
	double ExecutionFromPitch = 0.0;
	FVector ExecutionFromOffset = FVector::ZeroVector;
	double LastExecutionPitch = 0.0;
	FVector LastExecutionOffset = FVector::ZeroVector;
	/** 검 꽂힘·머릿속 폭발로 머리가 튀는 정도(감쇠). */
	float ExecutionJolt = 0.0f;
	FVector2D ExecutionJoltAxis = FVector2D::ZeroVector;
};
