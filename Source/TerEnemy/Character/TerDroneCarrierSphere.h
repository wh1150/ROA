#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "GameplayTagContainer.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Interaction/TerInteractable.h"
#include "Math/RandomStream.h"
#include "Player/Component/TerLockOnTarget.h"
#include "UI/TargetInfo/TerTargetInfoProvider.h"
#include "World/Spawn/TerDeathDropSource.h"
#include "World/Spawn/TerSelfDrivenEnemy.h"
#include "TerDroneCarrierSphere.generated.h"

class UAIHurtboxComponent;
class UAnimMontage;
class UAudioComponent;
class UBoxComponent;
class USoundBase;
class ULightComponent;
class UMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UTextRenderComponent;

UENUM(BlueprintType)
enum class ETerDroneCarrierPowerState : uint8
{
	/** 바닥에 박혀 출력 없음. 상호작용으로만 깨어난다. */
	Dormant,
	/** 깜빡이며 불이 들어온 뒤 부유 위치로 떠오르는 중. */
	PoweringUp,
	Active
};
class UTerAbilitySystemComponent;
class UTerDroneSquadComponent;
class UTerDroneCarrierDeathComponent;
class UTerAdaptivePoiseComponent;
class UTerScannableComponent;
class UTerEnemyAttributeSet;
class UTerMonsterDamageReceiverComponent;
class UTerSoundCatalogComponent;

/** 드론을 거느리는 부유 구체 엘리트 몬스터. 시각 컴포넌트는 BP에서 HoverPivot 아래에 붙인다. */
UCLASS()
class TERENEMY_API ATerDroneCarrierSphere : public APawn, public IAbilitySystemInterface, public ITerDamageable,
	public ITerLockOnTarget, public ITerTargetInfoProvider, public ITerInteractable, public ITerDeathDropSource,
	public ITerSelfDrivenEnemy
{
	GENERATED_BODY()
	friend class FTerDroneCarrierWeakPointTest;
	friend class FTerDroneRideFinisherTest;

public:
	ATerDroneCarrierSphere();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	bool TraceThrownDroneImpact(const FVector& Start, const FVector& End, FHitResult& OutHit, bool& bOutCoreHit) const;
	/** 아직 부서지는 중이 아니어서 확정된 막타를 받을 수 있는가. */
	bool CanTakeFinisher() const;
	virtual FVector GetDefaultLockOnPivotLocation() const override;
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const override;
	virtual UTerTargetInfoViewModel* CreateTargetInfoViewModel(UObject* Outer) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	virtual bool CanInteract_Implementation(const ATerCharacter* Interactor) const override;
	virtual void GetInteractionOptions_Implementation(const ATerCharacter* Interactor, TArray<FTerInteractionOption>& OutOptions) const override;
	virtual bool ExecuteInteractionOption_Implementation(ATerCharacter* Interactor, const FTerInteractionOption& Option) override;
	virtual bool TryGetInteractionApproachPlan_Implementation(const ATerCharacter* Interactor,
		const FTerInteractionOption& Option, FTerInteractionApproachPlan& OutPlan) const override;

	/** 잠든 상태에서만 동작한다. 깜빡임 → 부유 위치로 상승 → Active. */
	UFUNCTION(BlueprintCallable, Category="DroneCarrier|Power")
	void PowerUp();

	UFUNCTION(BlueprintPure, Category="DroneCarrier|Power")
	ETerDroneCarrierPowerState GetPowerState() const { return PowerState; }

	/** 플레이어를 인지해 홀로그램이 완전히 붉어진 뒤 true. */
	UFUNCTION(BlueprintPure, Category="DroneCarrier|Perception")
	bool IsInCombat() const { return bInCombat; }

	/** 개발용: 실제 피해 경로로 치명타를 넣어 사망 연출을 확인한다(쉬핑 빌드에서는 아무것도 하지 않는다). */
	UFUNCTION(BlueprintCallable, Category="DroneCarrier|Debug", meta=(DevelopmentOnly))
	void DebugKill();

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 사망 연출용. 호출 후 DeathLifeSpan 뒤 제거된다. */
	UFUNCTION(BlueprintImplementableEvent, Category="DroneCarrier")
	void OnDroneCarrierDied(FVector AttackDirection);

	/** 인지 연출(붉어짐)이 끝나 전투에 돌입한 순간. 드론 사출 등은 여기서 시작한다. */
	UFUNCTION(BlueprintImplementableEvent, Category="DroneCarrier|Perception")
	void OnDroneCarrierCombatStarted(AActor* Target);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="DroneCarrier")
	TObjectPtr<USceneComponent> SceneRoot;

	/** 부유 오프셋이 적용되는 피벗. 본체/VFX/Hurtbox를 이 아래에 둔다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="DroneCarrier")
	TObjectPtr<USceneComponent> HoverPivot;

	/** 몬스터 아래 지면에 붙는 기준점. 바닥 배기 플루이드처럼 부유와 무관하게 지면에 있어야 하는 연출을 이 아래에 둔다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="DroneCarrier")
	TObjectPtr<USceneComponent> GroundAnchor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UAIHurtboxComponent> Hurtbox;

	/** 잠든 동안만 켜지는 상호작용 감지 범위(Interactable 오브젝트 타입). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power")
	TObjectPtr<UBoxComponent> InteractionBounds;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power")
	TObjectPtr<UTerScannableComponent> ScannableComponent;

	/**
	 * 잠든 동안 메시 경계(BoundsScale) 배율. 상호작용 HUD 틀은 메시 경계 상자를 투영하므로,
	 * 기울어진 큰 구는 실제보다 넓게 잡힌다. 부팅하면 원래 배율로 되돌린다.
	 * 너무 낮추면 화면 가장자리나 가림 판정에서 구가 잘려 보일 수 있다.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power", meta=(ClampMin="0.3", ClampMax="1.0"))
	float DormantBoundsScale = 0.7f;

	/** 스캔 HUD에 보일 잠든 상태 설명. 이름은 DisplayName을 쓴다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power", meta=(MultiLine="true"))
	FText DormantScanDescription;

	/** 전투가 시작되면 드론을 내보내고, 모체가 파괴되면 모두 떨군다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="DroneCarrier|Drone")
	TObjectPtr<UTerDroneSquadComponent> DroneSquad;

	/** 사망 연출: 떨림 → 장갑 파열(스파크·전기) → 낙하 → LED 줄을 따라 조각나는 폭발. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="DroneCarrier|Death")
	TObjectPtr<UTerDroneCarrierDeathComponent> DeathComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
	TObjectPtr<UTerAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
	TObjectPtr<UTerEnemyAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UTerMonsterDamageReceiverComponent> DamageReceiverComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UTerSoundCatalogComponent> SoundCatalogComponent;

	FDelegateHandle HitSoundDelegateHandle;

	/** 잠에서 깨어날 때. */
	UPROPERTY(EditDefaultsOnly, Category="DroneCarrier|Sound")
	TObjectPtr<USoundBase> PowerUpSound;

	/** 부팅을 마친 뒤 죽을 때까지 HoverPivot에 붙어 반복한다. */
	UPROPERTY(EditDefaultsOnly, Category="DroneCarrier|Sound")
	TObjectPtr<USoundBase> HoverLoopSound;

	/** 깜빡임이 끝나고 떠오르기 시작할 때 HoverPivot에 붙어 한 번 재생된다(추진음). */
	UPROPERTY(EditDefaultsOnly, Category="DroneCarrier|Sound")
	TObjectPtr<USoundBase> LiftOffSound;

	/** 플레이어를 인지해 홀로그램이 완전히 붉어진 순간. */
	UPROPERTY(EditDefaultsOnly, Category="DroneCarrier|Sound")
	TObjectPtr<USoundBase> AlertSound;

	TWeakObjectPtr<UAudioComponent> HoverVoice;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UTerCombatComponent> CombatComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UTerAdaptivePoiseComponent> PoiseComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(Categories="Ter.Character.Type.Enemy"))
	FGameplayTag TargetRankTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="1"))
	float InitialHealth = 10000.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="1"))
	float InitialPoise = 1.0f;

	/** 설정 시 MaxHealth/MaxPoise를 FTerEnemyStatusTableRow 값으로 덮어쓴다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(RowType="/Script/TerEnemy.TerEnemyStatusTableRow"))
	FDataTableRowHandle BalanceRow;

	/** 사망 후 액터 제거까지의 시간(사망 연출 컴포넌트에 조각 메시가 없을 때만). 0이면 제거하지 않는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="0", Units="s"))
	float DeathLifeSpan = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="0"))
	float KillNuxReward = 300.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="LockOn")
	FVector LockOnOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="UI")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="UI", meta=(UseComponentPicker, AllowedClasses="/Script/Engine.MeshComponent"))
	TArray<FComponentReference> TargetInfoMeshes;

	// --------- Idle 부유 (FluidNinja MovingBall1 공식, 무게감 있게 느리고 작게 조정) ---------
	/** 배치 위치 아래에서 감지한 바닥부터 본체의 부유 중심까지의 높이. -1이면 배치 높이를 사용한다. */
	UPROPERTY(EditAnywhere, Category="DroneCarrier|Hover", meta=(ClampMin="-1", Units="cm"))
	float FlightHeightAboveGround = -1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hover")
	bool bHoverEnabled = true;

	/** 위치 궤적 시간 배율. 원본 0.1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hover", meta=(ClampMin="0"))
	float HoverSpeed = 0.04f;

	/** 원본 1.5. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hover", meta=(ClampMin="0"))
	float HoverAmplitude = 0.7f;

	/** 축별 이동 폭(cm). 실제 폭 = HoverRange * HoverAmplitude. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hover")
	FVector HoverRange = FVector(220.0, 220.0, 40.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hover")
	FVector HoverFrequency = FVector(4.37, 5.27, 11.42);

	/** 흔들림 각도(도). Pitch/Yaw = sin(경과시간 * HoverSwaySpeed) * 값. 원본 10 / 50. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hover")
	float HoverSwayPitch = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hover")
	float HoverSwayYaw = 10.0f;

	/** 흔들림 시간 배율(rad/s). 원본 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hover", meta=(ClampMin="0"))
	float HoverSwaySpeed = 0.25f;

	// --------- 잠든 상태 / 기동 ---------
	/** 끄면 배치 즉시 Active(기존 동작). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power")
	bool bStartDormant = true;

	/** 손으로 두드린 뒤 발차기 접촉 시점의 Interaction.Apply 이벤트로 전원을 켠다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power")
	TObjectPtr<UAnimMontage> PowerUpInteractionMontage;

	/** 잠든 동안 HoverPivot 자세. 바닥·쓰레기 더미에 박히도록 인스턴스마다 조정한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power", meta=(EditCondition="bStartDormant"))
	FVector DormantPivotOffset = FVector(0.0, 0.0, -180.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power", meta=(EditCondition="bStartDormant"))
	FRotator DormantPivotRotation = FRotator(14.0, 0.0, 8.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power")
	FText PowerUpPromptText;

	/** 불이 깜빡이며 점점 안정되는 시간. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power", meta=(ClampMin="0", Units="s"))
	float PowerUpFlickerDuration = 2.5f;

	/** 깜빡임 이후 잠든 자세에서 부유 자세로 떠오르는 시간. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power", meta=(ClampMin="0", Units="s"))
	float PowerUpRiseDuration = 3.0f;

	/** 상승 시작부터 표면 연기(셸)가 원래 투명도까지 서서히 켜지는 시간. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Power", meta=(ClampMin="0", Units="s"))
	float ShellFadeInDuration = 2.0f;

	// --------- 인지 / 홀로그램 라벨 ---------
	/** 부팅 완료(Active) 후 이 반경 안에 플레이어 폰이 들어오면 인지한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Perception", meta=(ClampMin="0", Units="cm"))
	float PerceptionRadius = 1500.0f;

	/** 구체 라벨(TextRender)에 적용할 홀로그램 머티리얼. Color/Opacity 파라미터를 상태에 따라 바꾼다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="DroneCarrier|Hologram")
	TObjectPtr<UMaterialInterface> HologramMaterial;

	/** 플레이어를 인지하지 못한 Idle 상태. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hologram")
	FLinearColor HologramIdleColor = FLinearColor(0.2f, 0.75f, 1.0f);

	/** 플레이어를 인지해 전투에 돌입한 상태. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hologram")
	FLinearColor HologramCombatColor = FLinearColor(1.0f, 0.08f, 0.04f);

	/** 인지 시 페이드 아웃/인이 바뀌는 간격. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hologram", meta=(ClampMin="0", Units="s"))
	float HologramPulseInterval = 0.5f;

	/** 하늘색에서 빨간색으로 완전히 바뀌는 시간. 펄스 한 주기(간격 * 2)의 배수면 완전히 켜진 상태로 끝난다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hologram", meta=(ClampMin="0", Units="s"))
	float HologramAlertDuration = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Hologram", meta=(ClampMin="0", ClampMax="1"))
	float HologramPulseMinOpacity = 0.1f;

	// --------- 전투 이동: 인지한 대상과 수평 거리 유지 ---------
	/** 전투 중 대상과 유지할 수평 거리(액터 중심 기준). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Combat Move", meta=(ClampMin="0", Units="cm"))
	float CombatKeepDistance = 500.0f;

	/** 이 범위 안에서는 멈춰 있는다(유지 거리 ± 값). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Combat Move", meta=(ClampMin="0", Units="cm"))
	float CombatDistanceTolerance = 60.0f;

	/** 최고 이동 속도. Idle 부유(최고 약 30cm/s)보다 조금 빠르게. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Combat Move", meta=(ClampMin="0", Units="cm/s"))
	float CombatMoveSpeed = 150.0f;

	/** 속도가 목표 속도로 따라가는 빠르기. 낮을수록 무겁게 출발·정지한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Combat Move", meta=(ClampMin="0"))
	float CombatMoveResponsiveness = 1.5f;

	// --------- FluidNinja 연출 연결 ---------
	/** 지면 위 GroundAnchor 높이(cm). 원본 바닥 배기 시뮬은 플레이어 캡슐 중심(약 95cm)에 있었다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Fluid")
	float GroundAnchorHeight = 95.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="DroneCarrier|Fluid", meta=(ClampMin="0", Units="cm"))
	float GroundTraceDistance = 5000.0f;

	/** 셸 머티리얼을 제공하는 NinjaLive ChildActorComponent 이름. 자식 액터 NinjaLive 컴포넌트의 MI_Output을 읽는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="DroneCarrier|Fluid")
	FName FluidShellSourceName = TEXT("FluidSphereFlow");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="DroneCarrier|Fluid")
	FName FluidShellMeshName = TEXT("SmokeShell");

	/**
	 * ChildActorComponent 이름 → 설정 클래스(NinjaLive 자식 BP).
	 * NinjaLive는 소유 액터 클래스가 정확히 NinjaLive_C일 때만 액터 모드(오버랩 브러시)로 동작하므로 자식 액터는 NinjaLive_C로 두고,
	 * 설정 클래스가 NinjaLive_C 기본값과 다르게 둔 값만 자식 BeginPlay 전에 복사한다.
	 */
	UPROPERTY(EditDefaultsOnly, Category="DroneCarrier|Fluid")
	TMap<FName, TSubclassOf<AActor>> FluidChildConfigs;

private:
	friend class UTerDroneCarrierDeathComponent;

	virtual void SetPendingDrop(const FTerPendingDrop& Drop) override;
	virtual FTerPendingDrop ConsumePendingDrop() override;
	void SetDeathDropFallbackLocation(const FVector& Location);

	UPROPERTY(Transient)
	FTerPendingDrop PendingDrop;

	bool bDeathDropConsumed = false;

	friend class FTerDroneCarrierReengagementTest;
	UFUNCTION()
	void HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);

	void InitAbilitySystemComponent();
	void UpdateHover();
	void GetHoverPose(FVector& OutLocation, FRotator& OutRotation) const;
	void UpdateGroundPlacement(bool bUseAsFlightReference);
	void TryBindFluidShell();
	void ApplyFluidChildConfigs();

	/** 자식 액터 Niagara/라이트/틱과 셸·라벨 표시를 끄거나 되돌린다. */
	void SetOutputsPowered(bool bPowered);
	void SetFlickerLightsOn(bool bOn);
	void UpdatePowerUp(float DeltaSeconds);
	void FinishPowerUp();
	/** bDormant면 자기 메시들의 BoundsScale에 DormantBoundsScale을 곱하고, 아니면 원래 값으로 되돌린다. */
	void ApplyDormantBounds(bool bDormant);

	TArray<TWeakObjectPtr<UMeshComponent>> DormantBoundsMeshes;
	TArray<float> DormantBoundsOriginalScales;

	void InitHologram();
	void SetHologram(const FLinearColor& Color, float Opacity) const;
	/** "Power" 파라미터가 있는 메시 머티리얼(상태 LED, 팬 발광)을 MID로 바꿔 모아둔다. 자식 액터 메시 포함. */
	void InitStatusMaterials();
	void SetStatusPower(float Power) const;
	/** 셸 MID의 AlphaMult를 원래 값 * Alpha로 둔다. 셸이 아직 바인딩 전이면 무시한다. */
	void SetShellFade(float Alpha) const;

	/** NinjaLive 셸 출력 MID와 원래 AlphaMult. */
	TWeakObjectPtr<UMaterialInstanceDynamic> ShellMID;
	float ShellBaseAlpha = 0.0f;

	/** 상태 LED/팬 발광 MID. Power는 전원, StatusColor/StatusOpacity는 홀로그램과 같이 바뀐다. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> StatusMIDs;
	void CheckPerception();
	void BeginAlert(AActor* Target);
	void ClearPerceivedTarget();
	void ReturnToIdle();
	void HandleTargetDeathTag(FGameplayTag Tag, int32 NewCount);
	UFUNCTION()
	void HandleTargetEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);
	void UpdateAlert(float DeltaSeconds);
	void UpdateCombatMove(float DeltaSeconds);

	FVector CombatVelocity = FVector::ZeroVector;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HologramMID;

	bool bAlerting = false;
	bool bInCombat = false;
	float AlertElapsed = 0.0f;
	TWeakObjectPtr<AActor> PerceivedTarget;
	TWeakObjectPtr<UAbilitySystemComponent> PerceivedTargetASC;
	FDelegateHandle TargetDeathHandle;
	FTimerHandle PerceptionTimer;

	FVector FlightBaseOffset = FVector::ZeroVector;
	float HoverTime = 0.0f;
	int32 FluidShellBindAttempts = 0;
	FTimerHandle FluidShellBindTimer;

	/** 상호작용 컴포넌트가 실행 직전 옵션을 StableId로 재검증하므로 고정 ID가 필요하다. */
	FName PowerUpOptionId;
	ETerDroneCarrierPowerState PowerState = ETerDroneCarrierPowerState::Active;
	float PowerUpElapsed = 0.0f;
	float NextFlickerTime = 0.0f;
	bool bOutputsPowered = true;
	FRandomStream FlickerStream;
	TEnumAsByte<ECollisionEnabled::Type> HurtboxCollision = ECollisionEnabled::NoCollision;

	/** 잠들 때 꺼둔 틱만 다시 켠다. */
	TArray<TWeakObjectPtr<AActor>> DormantTickActors;
	TArray<TWeakObjectPtr<UActorComponent>> DormantTickComponents;
	TArray<TWeakObjectPtr<ULightComponent>> FlickerLights;
	TArray<TWeakObjectPtr<UTextRenderComponent>> FlickerTexts;
};
