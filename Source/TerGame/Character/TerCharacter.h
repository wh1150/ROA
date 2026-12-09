#pragma once

#include "AbilitySystemInterface.h"
#include "Camera/TerCameraComponent.h"
#include "Combat/Damage/TerDamageable.h"
#include "ModularCharacter.h"
#include "Perception/AISightTargetInterface.h"
#include "TerCharacter.generated.h"

class UAbilitySystemComponent;
class UAnimMontage;
class UTerCharacterSoundData;
class UTerSoundCatalogComponent;
class UTerPlayerAbilitySystemComponent;
class UTerCharacterMovementComponent;
class UTerWeaponPresentationComponent;
class UTerComboComponent;
class UTerCameraComponent;
class UTerCameraMode_Focus;
class UTerLockOnComponent;
class UTerLookAtComponent;
class UTerPlayerAttackComponent;
class UTerAttackAreaComponent;
class UTerDamageReceiverComponent;
class UTerPoiseComponent;
class UTerCombatComponent;
class UTerPlayerCombatComponent;
class UTerPlayerShieldVFXComponent;
class UTerPlayerCombatStateComponent;
class UTerInteractionComponent;
class UTerEquipmentActorComponent;
class UTerPlayerAfterimageComponent;
class UTerBulletReflectComponent;
class UInputAction;
struct FInputActionValue;
struct FTerCombatStateMessage;
struct FTerPlayerActionStateMessage;

namespace TerCharacterFacing
{
	/** Returns Character Mesh root-bone facing, or actor yaw when the pose is unavailable. */
	TERGAME_API float GetVisibleFacingYaw(const ACharacter* Character);
}

/**
 * Ter player character. The PlayerState owns the Ability System Component;
 * this character becomes its avatar while possessed.
 */
UCLASS()
class TERGAME_API ATerCharacter : public AModularCharacter, public IAbilitySystemInterface, public ITerDamageable, public IAISightTargetInterface
{
	GENERATED_BODY()

public:
	ATerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Sound")
	TObjectPtr<UTerCharacterSoundData> SoundData = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Sound")
	TObjectPtr<UTerSoundCatalogComponent> SoundCatalogComponent;

	//~IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~End of IAbilitySystemInterface

	//~ITerDamageable
	virtual bool ReceiveCombatHit(const FTerCombatHitRequest& Request) override;
	//~End of ITerDamageable

	UFUNCTION(BlueprintPure, Category="Ter|AbilitySystem")
	UTerPlayerAbilitySystemComponent* GetTerAbilitySystemComponent() const;

	UFUNCTION(BlueprintPure, Category="Ter|Character")
	UTerCharacterMovementComponent* GetTerCharacterMovement() const;

	UFUNCTION(BlueprintPure, Category="Ter|Character")
	UTerWeaponPresentationComponent* GetWeaponPresentationComponent() const { return WeaponPresentationComponent; }
	UTerEquipmentActorComponent* GetEquipmentActorComponent() const { return EquipmentActorComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Afterimage")
	UTerPlayerAfterimageComponent* GetAfterimageComponent() const { return AfterimageComponent; }
	
	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerComboComponent* GetComboComponent() const;

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerPlayerAttackComponent* GetAttackTraceComponent() const { return AttackTraceComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerAttackAreaComponent* GetAttackAreaComponent() const { return AttackAreaComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerLockOnComponent* GetLockOnComponent() const { return LockOnComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|LookAt")
	UTerLookAtComponent* GetLookAtComponent() const { return LookAtComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerDamageReceiverComponent* GetDamageReceiverComponent() const { return DamageReceiverComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerPoiseComponent* GetPoiseComponent() const { return PoiseComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerCombatComponent* GetCombatComponent() const { return CombatComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerPlayerCombatComponent* GetPlayerCombatComponent() const;

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerPlayerCombatStateComponent* GetPlayerCombatStateComponent() const;

	UTerBulletReflectComponent* GetBulletReflectComponent() const { return BulletReflectComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Camera")
	UTerCameraComponent* GetTerCameraComponent() const { return CameraComponent; }
	TSubclassOf<UTerCameraMode> GetPingCameraModeClass() const;
	TSubclassOf<UTerCameraMode_Focus> GetDeathCameraModeClass() const;
	UTerInteractionComponent* GetInteractionComponent() const { return InteractionComponent; }
	UAnimMontage* GetCommonPickupMontage() const { return CommonPickupMontage; }
	/** 지금 눌린 이동 입력(X: 오른쪽, Y: 앞). 이동 입력이 무시되는 중(탑승 등)에도 읽힌다. */
	FVector2D GetRawMoveInput() const;

	//~APawn interface
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void FaceRotation(FRotator NewControlRotation, float DeltaTime = 0.0f) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void OnRep_PlayerState() override;
	virtual void Landed(const FHitResult& Hit) override;
	//~End of APawn interface
	
	// AI와 높이 차 있을 때 시야 처리를 위함.
	virtual UAISense_Sight::EVisibilityResult CanBeSeenFrom(const FCanBeSeenFromContext& Context, FVector& OutSeenLocation, int32& OutNumberOfLoSChecksPerformed, int32& OutNumberOfAsyncLosCheckRequested, float& OutSightStrength, int32* UserData, const FOnPendingVisibilityQueryProcessedDelegate* Delegate) override;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Optional Combat mode. Empty uses the camera component default mode. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera", meta=(AllowPrivateAccess="true"))
	TSubclassOf<UTerCameraMode> CombatCameraModeClass;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera", meta=(AllowPrivateAccess="true"))
	TSubclassOf<UTerCameraMode> PingCameraModeClass;

	/** User-authored Focus BP with an Orbit profile at Ter.Camera.Profile.Death. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Camera", meta=(AllowPrivateAccess="true"))
	TSubclassOf<UTerCameraMode_Focus> DeathCameraModeClass;

	void InitializeCameraPolicy();
	void UninitializeCameraPolicy();
	void OnCameraCombatStateMessage(FGameplayTag Channel, const FTerCombatStateMessage& Message);
	void OnCameraActionStateMessage(FGameplayTag Channel, const FTerPlayerActionStateMessage& Message);
	void OnCameraSprintStateChanged(bool bActive);
	
	// 달리기 시 Walker 시야처리
	void HandleSprintNoiseStateChanged(bool bActive);
	void ReportSprintNoise();
	FDelegateHandle SprintNoiseListener;
	FTimerHandle SprintNoiseTimerHandle;
	
	/** 질주 중 적이 들을 수 있는 소리를 내는 간격 */
	UPROPERTY(EditDefaultsOnly, Category="AI|Noise", meta=(Units="s", ClampMin="0.05"))
	float SprintNoiseInterval = 0.25f;
	
	FTerCameraRequestHandle CombatCameraRequest;
	FGameplayMessageListenerHandle CameraCombatStateListener;
	FGameplayMessageListenerHandle CameraActionStateListener;
	FDelegateHandle CameraSprintStateListener;
	bool bCameraPolicyInitialized = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerComboComponent> ComboComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerPlayerAttackComponent> AttackTraceComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerAttackAreaComponent> AttackAreaComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerLockOnComponent> LockOnComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|LookAt", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerLookAtComponent> LookAtComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerDamageReceiverComponent> DamageReceiverComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerPoiseComponent> PoiseComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerCombatComponent> CombatComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Shield VFX", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerPlayerShieldVFXComponent> ShieldVFXComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerPlayerCombatStateComponent> PlayerCombatStateComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Combat", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerBulletReflectComponent> BulletReflectComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Camera", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerCameraComponent> CameraComponent;

	UPROPERTY(VisibleAnywhere, Category="Ter|Interaction")
	TObjectPtr<UTerInteractionComponent> InteractionComponent;

	/** Player-owned fallback motion shared by pickups whose Fragment uses UseCommon. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Interaction", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UAnimMontage> CommonPickupMontage;

	void InitializeAbilitySystem();
	void UninitializeAbilitySystem();

	void Input_Move(const FInputActionValue& Value);
	void Input_MoveWorldSpace(const FInputActionValue& Value);
	void Input_Dash();
	void Input_Sprint();
	void Input_Walk();
	void Input_Strafe();
	void Input_Aim(const FInputActionValue& Value);
	bool IsGuardStunned() const;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Input")
	TObjectPtr<const UInputAction> MoveInputAction;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Input")
	TObjectPtr<const UInputAction> MoveWorldSpaceInputAction;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Input")
	TObjectPtr<const UInputAction> SprintInputAction;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Input")
	TObjectPtr<const UInputAction> WalkInputAction;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Input")
	TObjectPtr<const UInputAction> StrafeInputAction;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Input")
	TObjectPtr<const UInputAction> AimInputAction;

	UPROPERTY(VisibleAnywhere, Category="Ter|Presentation")
	TObjectPtr<UTerWeaponPresentationComponent> WeaponPresentationComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Afterimage", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerPlayerAfterimageComponent> AfterimageComponent;

	/** Spawns the actors the player's equipment requires, such as the cooperative attack device. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Equipment", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerEquipmentActorComponent> EquipmentActorComponent;
};
