// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TransformMotion/TerPresentationMotionTypes.h"
#include "TransformMotion/TerTransformTransitionTypes.h"
#include "TerWeaponPresentationComponent.generated.h"

class UMeshComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class ATerPresentationActor;
class UTerAttackMotionData;
class UTerFloatingMotionComponent;
class UTerSmearEffectPreset;
class UTerTransformFollowComponent;
class UTerTransformTransitionComponent;
class UTerTransformTransitionStrategy;
struct FAnimNotifyEvent;
struct FAnimNotifyEventReference;

struct FTerWeaponSmearNotifyRequest
{
	TWeakObjectPtr<USkeletalMeshComponent> MeshComponent;
	TWeakObjectPtr<ATerPresentationActor> PresentationActor;
	const FAnimNotifyEvent* NotifyEvent = nullptr;
	int32 MontageInstanceId = INDEX_NONE;
	int32 RequestId = INDEX_NONE;
};

UENUM(BlueprintType)
enum class ETerWeaponPresentationState : uint8
{
	Stowed,
	Action
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
	FTerWeaponPresentationStateChanged,
	ETerEquipmentSlot,
	EquipmentSlot,
	ETerWeaponPresentationState,
	PresentationState);

USTRUCT()
struct FTerPresentedMeshEntry
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<ATerPresentationActor> PresentationActor;

	UPROPERTY(Transient)
	TObjectPtr<UMeshComponent> MeshComponent;

	UPROPERTY(Transient)
	TObjectPtr<UTerTransformFollowComponent> FollowComponent;

	UPROPERTY(Transient)
	TObjectPtr<UTerFloatingMotionComponent> FloatingMotionComponent;

	UPROPERTY(Transient)
	TObjectPtr<UTerTransformTransitionComponent> TransitionComponent;

	FName StowedTargetSocketName;
	FTransform StowedTargetTransform;
	FTerTransformFollowSettings FollowSettings;
	FTerFloatingMotionSettings FloatingMotionSettings;
	FName ActionSocketName;
	FTransform ActionRelativeTransform;
	FTransform ActiveActionRelativeTransform = FTransform::Identity;
	ETerWeaponPresentationState PresentationState = ETerWeaponPresentationState::Stowed;
};

/** Character-owned runtime presentation for equipped weapons. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerWeaponPresentationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerWeaponPresentationComponent();

	UFUNCTION(BlueprintCallable, Category="Ter|WeaponPresentation")
	bool SetEquipmentVisual(
		ETerEquipmentSlot EquipmentSlot,
		TSubclassOf<ATerPresentationActor> PresentationActorClass,
		FName StowedTargetSocketName,
		const FTransform& StowedTargetTransform,
		const FTerTransformFollowSettings& FollowSettings,
		const FTerFloatingMotionSettings& FloatingMotionSettings,
		const FTransform& ActionRelativeTransform);

	UFUNCTION(BlueprintCallable, Category="Ter|WeaponPresentation")
	bool SetEquipmentSkeletalVisual(
		ETerEquipmentSlot EquipmentSlot,
		USkeletalMesh* PresentationMesh,
		FName StowedTargetSocketName,
		const FTransform& StowedTargetTransform,
		const FTerTransformFollowSettings& FollowSettings,
		const FTerFloatingMotionSettings& FloatingMotionSettings,
		const FTransform& ActionRelativeTransform);

	UFUNCTION(BlueprintCallable, Category="Ter|WeaponPresentation")
	bool ClearEquipmentVisual(ETerEquipmentSlot EquipmentSlot);

	/** Only one weapon may be in Action state. Transitioning one stows the previous Action weapon. */
	UFUNCTION(BlueprintCallable, Category="Ter|WeaponPresentation")
	bool SetWeaponPresentationState(ETerEquipmentSlot EquipmentSlot, ETerWeaponPresentationState PresentationState,
		const UTerAttackMotionData* AttackMotion = nullptr, FName ActionSocketOverride = NAME_None);

	/** Action state for a non-attack action (for example guard) with its own hand socket and offset. */
	bool SetWeaponActionState(ETerEquipmentSlot EquipmentSlot, FName ActionSocketName, const FTransform& ActionRelativeTransform);

	UFUNCTION(BlueprintPure, Category="Ter|WeaponPresentation")
	UMeshComponent* GetPresentedMesh(ETerEquipmentSlot EquipmentSlot) const;

	UFUNCTION(BlueprintPure, Category="Ter|WeaponPresentation")
	ATerPresentationActor* GetPresentedActor(ETerEquipmentSlot EquipmentSlot) const;

	/** Returns true when the action weapon handles the smear. Null EffectPreset uses the weapon's AttackSmearEffectPreset. */
	bool StartNotifySmear(USkeletalMeshComponent* MeshComponent, const FAnimNotifyEventReference& EventReference,
		UTerSmearEffectPreset* EffectPreset = nullptr);
	/** Returns true when a weapon smear started by StartNotifySmear was ended. */
	bool EndNotifySmear(USkeletalMeshComponent* MeshComponent, const FAnimNotifyEventReference& EventReference);

	UPROPERTY(BlueprintAssignable, Category="Ter|WeaponPresentation")
	FTerWeaponPresentationStateChanged OnWeaponPresentationStateChanged;

	/** Shared timing used when a weapon moves between its Stowed and Action targets. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Weapon Presentation|Transition")
	FTerTransformTransitionSettings TransitionSettings;

	/** Optional path override. When unset, each transition component uses its built-in Linear strategy. */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadWrite, Category="Weapon Presentation|Transition")
	TObjectPtr<UTerTransformTransitionStrategy> TransitionStrategy;

	UFUNCTION(BlueprintNativeEvent, Category="Ter|WeaponPresentation", meta=(DisplayName="On Weapon Presentation State Changed"))
	void ReceiveWeaponPresentationStateChanged(ETerEquipmentSlot EquipmentSlot, ETerWeaponPresentationState PresentationState);
	virtual void ReceiveWeaponPresentationStateChanged_Implementation(
		ETerEquipmentSlot EquipmentSlot,
		ETerWeaponPresentationState PresentationState);

private:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	bool InitializePresentedMesh(
		ETerEquipmentSlot EquipmentSlot,
		UMeshComponent* MeshComponent,
		FName StowedTargetSocketName,
		const FTransform& StowedTargetTransform,
		const FTerTransformFollowSettings& FollowSettings,
		const FTerFloatingMotionSettings& FloatingMotionSettings,
		const FTransform& ActionRelativeTransform,
		ATerPresentationActor* PresentationActor = nullptr);
	bool SetWeaponPresentationStateWithAction(
		ETerEquipmentSlot EquipmentSlot,
		ETerWeaponPresentationState PresentationState,
		FName MotionActionSocketName,
		const FTransform& MotionActionRelativeTransform);
	bool AttachPresentedMesh(
		FTerPresentedMeshEntry& Entry,
		ETerWeaponPresentationState PresentationState,
		bool bSnapToTarget = false);
	void SyncAttackTraceWeaponMesh() const;
	void RemovePresentedMesh(ETerEquipmentSlot EquipmentSlot);

	UPROPERTY(Transient)
	TMap<ETerEquipmentSlot, FTerPresentedMeshEntry> PresentedMeshes;

	TArray<FTerWeaponSmearNotifyRequest> SmearNotifyRequests;

	ETerEquipmentSlot ActionEquipmentSlot = ETerEquipmentSlot::None;
};
