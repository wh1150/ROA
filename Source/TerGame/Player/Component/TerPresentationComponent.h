// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "TerPresentationComponent.generated.h"

class UMeshComponent;
class USkeletalMesh;
class UStaticMesh;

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

	FName StowedSocketName;
	FTransform StowedRelativeTransform;
	FName ActionSocketName;
	FTransform ActionRelativeTransform;
	ETerWeaponPresentationState PresentationState = ETerWeaponPresentationState::Stowed;
};

/** Character-owned runtime presentation for equipment and future cosmetic meshes. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPresentationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPresentationComponent();

	/** Creates or replaces a static equipment mesh for a slot, initially attached in the stowed state. */
	UFUNCTION(BlueprintCallable, Category="Ter|Presentation")
	bool SetEquipmentVisual(
		ETerEquipmentSlot EquipmentSlot,
		UStaticMesh* PresentationMesh,
		FName StowedSocketName,
		const FTransform& StowedRelativeTransform,
		FName ActionSocketName,
		const FTransform& ActionRelativeTransform);

	/** Creates or replaces a skeletal equipment mesh for a slot, initially attached in the stowed state. */
	UFUNCTION(BlueprintCallable, Category="Ter|Presentation")
	bool SetEquipmentSkeletalVisual(
		ETerEquipmentSlot EquipmentSlot,
		USkeletalMesh* PresentationMesh,
		FName StowedSocketName,
		const FTransform& StowedRelativeTransform,
		FName ActionSocketName,
		const FTransform& ActionRelativeTransform);

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation")
	bool ClearEquipmentVisual(ETerEquipmentSlot EquipmentSlot);

	/** Reattaches the existing equipment mesh between its stowed and action sockets. */
	UFUNCTION(BlueprintCallable, Category="Ter|Presentation")
	bool SetWeaponPresentationState(ETerEquipmentSlot EquipmentSlot, ETerWeaponPresentationState PresentationState);

	UFUNCTION(BlueprintPure, Category="Ter|Presentation")
	UMeshComponent* GetPresentedMesh(ETerEquipmentSlot EquipmentSlot) const;

	/** Hook for presentation-specific effects such as weapon dissolve; this component does not animate materials. */
	UPROPERTY(BlueprintAssignable, Category="Ter|Presentation")
	FTerWeaponPresentationStateChanged OnWeaponPresentationStateChanged;

	UFUNCTION(BlueprintNativeEvent, Category="Ter|Presentation", meta=(DisplayName="On Weapon Presentation State Changed"))
	void ReceiveWeaponPresentationStateChanged(ETerEquipmentSlot EquipmentSlot, ETerWeaponPresentationState PresentationState);
	virtual void ReceiveWeaponPresentationStateChanged_Implementation(
		ETerEquipmentSlot EquipmentSlot,
		ETerWeaponPresentationState PresentationState);

private:
	bool AttachPresentedMesh(FTerPresentedMeshEntry& Entry, ETerWeaponPresentationState PresentationState);
	void RemovePresentedMesh(ETerEquipmentSlot EquipmentSlot);

	UPROPERTY(Transient)
	TMap<ETerEquipmentSlot, FTerPresentedMeshEntry> PresentedMeshes;
};
