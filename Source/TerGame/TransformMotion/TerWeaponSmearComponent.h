// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "TerWeaponSmearComponent.generated.h"

class UMaterialInstanceDynamic;
class UMeshComponent;
class UTerSmearEffectPreset;

/** Drives the Dynamic Smears MF_Smear material on a single static mesh, following the owner actor's movement. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerWeaponSmearComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerWeaponSmearComponent();

	/** Must be called before BeginPlay; the mesh's materials are converted to dynamic instances at BeginPlay. */
	void SetTargetMesh(UMeshComponent* InTargetMesh);

	/** Re-creates the dynamic material instances, e.g. after the target mesh or its materials change. */
	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Smear")
	void RefreshMaterials();

	/** Applies the preset and starts the smear. Calling again while active only updates the preset values. */
	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Smear")
	void StartSmear(UTerSmearEffectPreset* EffectPreset);

	/** Fades the smear out over the preset's FadeOutDuration, or cuts it off when bImmediate is true. */
	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Smear")
	void StopSmear(bool bImmediate);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;

private:
	void SetScalarParameter(FName ParameterName, float Value) const;
	void SetSmearVector(const FVector& Vector) const;
	void FinishSmear();

	UPROPERTY(Transient)
	TObjectPtr<UMeshComponent> TargetMesh;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MaterialInstances;

	FVector SmearEndLocation = FVector::ZeroVector;
	float CatchUpSpeed = 10.0f;
	float FadeOutDuration = 0.1f;
	float DistanceOnFadeStart = 0.0f;
	float TimeSinceFadeStarted = 0.0f;
	bool bSmearActive = false;
};
