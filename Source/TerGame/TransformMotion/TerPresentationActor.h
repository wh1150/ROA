// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameFramework/Actor.h"
#include "TerPresentationActor.generated.h"

class UCapsuleComponent;
class UStaticMeshComponent;
class UTerAttackSoundComponent;
class UTerHitVFXComponent;
class UTerSmearEffectPreset;
class UTerWeaponSmearComponent;
class UTerWeaponScarComponent;
class UTerWeaponTrailComponent;

UENUM(BlueprintType)
enum class ETerWeaponPresentationState : uint8
{
	Stowed,
	Action
};

USTRUCT()
struct FTerSmearRequest
{
	GENERATED_BODY()

	int32 Id = INDEX_NONE;

	UPROPERTY(Transient)
	TObjectPtr<UTerSmearEffectPreset> EffectPreset;
};

UCLASS(Blueprintable)
class TERGAME_API ATerPresentationActor : public AActor
{
	GENERATED_BODY()

public:
	ATerPresentationActor();

	UFUNCTION(BlueprintPure, Category="Ter|Presentation|Trail")
	UTerWeaponTrailComponent* GetTrailComponent() const { return TrailComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Presentation")
	UStaticMeshComponent* GetMeshComponent() const { return MeshComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Presentation")
	UCapsuleComponent* GetAvoidanceShape() const { return AvoidanceShape; }

	UFUNCTION(BlueprintPure, Category="Ter|Presentation|Smear")
	UTerWeaponSmearComponent* GetSmearComponent() const { return SmearComponent; }

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Smear")
	int32 StartSmearRequest(UTerSmearEffectPreset* EffectPreset);

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Smear")
	void EndSmearRequest(int32 RequestId);

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Smear")
	void ResetSmearRequests();

	/** Optional hook for extra presentation; SmearComponent already handles the smear itself. */
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Presentation|Smear")
	void ReceiveSmearChanged(bool bActive, UTerSmearEffectPreset* EffectPreset, bool bImmediate);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Presentation|Smear")
	TObjectPtr<UTerSmearEffectPreset> AttackSmearEffectPreset;

protected:
	virtual void BeginPlay() override;

private:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** Active requests use the newest preset. Inactive changes fade out unless bImmediate. */
	void ApplySmearChange(bool bActive, UTerSmearEffectPreset* EffectPreset, bool bImmediate);

	UPROPERTY(Transient)
	TArray<FTerSmearRequest> SmearRequests;

	int32 LastSmearRequestId = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	/**
	 * Shape the Stowed weapon keeps away from solid things (see the weapon's Follow avoidance settings). Fit it to the
	 * blade in the weapon Blueprint. Shape only: its collision stays off so no other query ever hits it.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UCapsuleComponent> AvoidanceShape;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation|Smear", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerWeaponSmearComponent> SmearComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation|Sound", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerAttackSoundComponent> AttackSoundComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation|VFX", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerHitVFXComponent> AttackHitVFX;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation|Scar", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerWeaponScarComponent> ScarComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation|Trail", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UTerWeaponTrailComponent> TrailComponent;
};
