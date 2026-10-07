// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameFramework/Actor.h"

#include "TerPrototypeMonster.generated.h"

class ATerSuget;
class APawn;
class UPrimitiveComponent;
class UTerScannableComponent;
class USphereComponent;
class UStaticMeshComponent;

/** Red prototype cube with separate encounter and disengage ranges. */
UCLASS(Blueprintable, meta=(DisplayName="Ter Prototype Monster"))
class TERGAME_API ATerPrototypeMonster : public AActor
{
	GENERATED_BODY()

public:
	ATerPrototypeMonster();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category="Ter|Prototype")
	bool IsEncounterActive() const { return bEncounterActive; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	TObjectPtr<UStaticMeshComponent> CubeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	TObjectPtr<USphereComponent> ThreatRange;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	TObjectPtr<USphereComponent> DisengageRange;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	TObjectPtr<UTerScannableComponent> ScannableComponent;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Prototype")
	FLinearColor PrototypeColor = FLinearColor(0.9f, 0.02f, 0.02f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Prototype", meta=(ClampMin="0.0"))
	float ThreatRadius = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Prototype", meta=(ClampMin="0.0"))
	float DisengageRadius = 1600.0f;

private:
	UFUNCTION()
	void HandleThreatBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleDisengageEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex);

	void ActivateEncounter(APawn* PlayerPawn);
	void DeactivateEncounter();

	UPROPERTY()
	TSet<TObjectPtr<ATerSuget>> ThreatenedSugets;

	TWeakObjectPtr<APawn> EncounterPlayer;

	bool bEncounterActive = false;
};
