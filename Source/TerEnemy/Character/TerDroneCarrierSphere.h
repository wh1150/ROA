#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameFramework/Pawn.h"
#include "GameplayTagContainer.h"
#include "Combat/Damage/TerDamageable.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Player/Component/TerLockOnTarget.h"
#include "UI/TargetInfo/TerTargetInfoProvider.h"
#include "TerDroneCarrierSphere.generated.h"

class UAIHurtboxComponent;
class UTerAbilitySystemComponent;
class UTerAdaptivePoiseComponent;
class UTerEnemyAttributeSet;
class UTerMonsterDamageReceiverComponent;

/** 드론을 거느리는 부유 구체 엘리트 몬스터. 시각 컴포넌트는 BP에서 HoverPivot 아래에 붙인다. */
UCLASS()
class TERENEMY_API ATerDroneCarrierSphere : public APawn, public IAbilitySystemInterface, public ITerDamageable, public ITerLockOnTarget, public ITerTargetInfoProvider
{
	GENERATED_BODY()

public:
	ATerDroneCarrierSphere();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const override;
	virtual UTerTargetInfoViewModel* CreateTargetInfoViewModel(UObject* Outer) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 사망 연출용. 호출 후 DeathLifeSpan 뒤 제거된다. */
	UFUNCTION(BlueprintImplementableEvent, Category="DroneCarrier")
	void OnDroneCarrierDied(FVector AttackDirection);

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

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
	TObjectPtr<UTerAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
	TObjectPtr<UTerEnemyAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UTerMonsterDamageReceiverComponent> DamageReceiverComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UTerCombatComponent> CombatComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<UTerAdaptivePoiseComponent> PoiseComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(Categories="Ter.Character.Type.Enemy"))
	FGameplayTag TargetRankTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="1"))
	float InitialHealth = 3000.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="1"))
	float InitialPoise = 1.0f;

	/** 설정 시 MaxHealth/MaxPoise를 FTerEnemyStatusTableRow 값으로 덮어쓴다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(RowType="/Script/TerEnemy.TerEnemyStatusTableRow"))
	FDataTableRowHandle BalanceRow;

	/** 사망 후 액터 제거까지의 시간. 0이면 제거하지 않는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Combat", meta=(ClampMin="0", Units="s"))
	float DeathLifeSpan = 3.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="LockOn")
	FVector LockOnOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="UI")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="UI", meta=(UseComponentPicker, AllowedClasses="/Script/Engine.MeshComponent"))
	TArray<FComponentReference> TargetInfoMeshes;

	// --------- Idle 부유 (FluidNinja MovingBall1 공식, 무게감 있게 느리고 작게 조정) ---------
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
	UFUNCTION()
	void HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection);

	void InitAbilitySystemComponent();
	void UpdateHover();
	void SnapGroundAnchor();
	void TryBindFluidShell();
	void ApplyFluidChildConfigs();

	float HoverTime = 0.0f;
	int32 FluidShellBindAttempts = 0;
	FTimerHandle FluidShellBindTimer;
};
