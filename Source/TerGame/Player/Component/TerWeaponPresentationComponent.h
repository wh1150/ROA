// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Presentation/TerPresentationMotionTypes.h"
#include "TerWeaponPresentationComponent.generated.h"

class UMeshComponent;
class USkeletalMesh;
class UStaticMesh;
class UTerFloatingMotionComponent;
class UTerTransformFollowComponent;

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
	TObjectPtr<UMeshComponent> MeshComponent;

	UPROPERTY(Transient)
	TObjectPtr<UTerTransformFollowComponent> FollowComponent;

	UPROPERTY(Transient)
	TObjectPtr<UTerFloatingMotionComponent> FloatingMotionComponent;

	FName StowedTargetSocketName;
	FTransform StowedTargetTransform;
	FTerTransformFollowSettings FollowSettings;
	FTerFloatingMotionSettings FloatingMotionSettings;
	FName ActionSocketName;
	FTransform ActionRelativeTransform;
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
		UStaticMesh* PresentationMesh,
		FName StowedTargetSocketName,
		const FTransform& StowedTargetTransform,
		const FTerTransformFollowSettings& FollowSettings,
		const FTerFloatingMotionSettings& FloatingMotionSettings,
		FName ActionSocketName,
		const FTransform& ActionRelativeTransform);

	UFUNCTION(BlueprintCallable, Category="Ter|WeaponPresentation")
	bool SetEquipmentSkeletalVisual(
		ETerEquipmentSlot EquipmentSlot,
		USkeletalMesh* PresentationMesh,
		FName StowedTargetSocketName,
		const FTransform& StowedTargetTransform,
		const FTerTransformFollowSettings& FollowSettings,
		const FTerFloatingMotionSettings& FloatingMotionSettings,
		FName ActionSocketName,
		const FTransform& ActionRelativeTransform);

	UFUNCTION(BlueprintCallable, Category="Ter|WeaponPresentation")
	bool ClearEquipmentVisual(ETerEquipmentSlot EquipmentSlot);

	/** Only one weapon may be in Action state. Transitioning one stows the previous Action weapon. */
	UFUNCTION(BlueprintCallable, Category="Ter|WeaponPresentation")
	bool SetWeaponPresentationState(ETerEquipmentSlot EquipmentSlot, ETerWeaponPresentationState PresentationState);

	UFUNCTION(BlueprintPure, Category="Ter|WeaponPresentation")
	UMeshComponent* GetPresentedMesh(ETerEquipmentSlot EquipmentSlot) const;

	UPROPERTY(BlueprintAssignable, Category="Ter|WeaponPresentation")
	FTerWeaponPresentationStateChanged OnWeaponPresentationStateChanged;

	UFUNCTION(BlueprintNativeEvent, Category="Ter|WeaponPresentation", meta=(DisplayName="On Weapon Presentation State Changed"))
	void ReceiveWeaponPresentationStateChanged(ETerEquipmentSlot EquipmentSlot, ETerWeaponPresentationState PresentationState);
	virtual void ReceiveWeaponPresentationStateChanged_Implementation(
		ETerEquipmentSlot EquipmentSlot,
		ETerWeaponPresentationState PresentationState);

private:
	bool InitializePresentedMesh(
		ETerEquipmentSlot EquipmentSlot,
		UMeshComponent* MeshComponent,
		FName StowedTargetSocketName,
		const FTransform& StowedTargetTransform,
		const FTerTransformFollowSettings& FollowSettings,
		const FTerFloatingMotionSettings& FloatingMotionSettings,
		FName ActionSocketName,
		const FTransform& ActionRelativeTransform);
	bool AttachPresentedMesh(FTerPresentedMeshEntry& Entry, ETerWeaponPresentationState PresentationState);
	void RemovePresentedMesh(ETerEquipmentSlot EquipmentSlot);

	UPROPERTY(Transient)
	TMap<ETerEquipmentSlot, FTerPresentedMeshEntry> PresentedMeshes;

	ETerEquipmentSlot ActionEquipmentSlot = ETerEquipmentSlot::None;
};
