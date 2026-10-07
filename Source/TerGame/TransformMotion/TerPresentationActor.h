// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameFramework/Actor.h"
#include "TransformMotion/TerTransformTransitionTypes.h"
#include "TerPresentationActor.generated.h"

class UStaticMeshComponent;
class UTerSmearEffectPreset;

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

	UFUNCTION(BlueprintPure, Category="Ter|Presentation")
	UStaticMeshComponent* GetMeshComponent() const { return MeshComponent; }

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Smear")
	int32 StartSmearRequest(UTerSmearEffectPreset* EffectPreset);

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Smear")
	void EndSmearRequest(int32 RequestId);

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Smear")
	void ResetSmearRequests();

	/** Active requests use the newest preset. Reset requests stop the effect immediately. */
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Presentation|Smear")
	void ReceiveSmearChanged(bool bActive, UTerSmearEffectPreset* EffectPreset, bool bImmediate);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Presentation|Smear")
	TObjectPtr<UTerSmearEffectPreset> AttackSmearEffectPreset;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Presentation|Smear")
	TObjectPtr<UTerSmearEffectPreset> TransitionSmearEffectPreset;

	void StartTransitionSmear();
	void EndTransitionSmear();

	UFUNCTION()
	void OnPresentationTransitionFinished(ETerTransformTransitionResult Result, int32 Revision, FTransform FinalTransform);

private:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(Transient)
	TArray<FTerSmearRequest> SmearRequests;

	int32 LastSmearRequestId = 0;
	int32 TransitionSmearRequestId = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Presentation", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> MeshComponent;
};
