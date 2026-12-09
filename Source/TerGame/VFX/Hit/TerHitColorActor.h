#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerHitColorActor.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class UTerHitColorProfile;
class USceneCaptureComponent2D;
class UPostProcessComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTextureRenderTarget2D;
class FTerHitColorPass;

// Created by actual hit profiles; no map actor is required.
UCLASS(NotBlueprintable)
class TERGAME_API ATerHitColorActor : public AActor
{
	GENERATED_BODY()
public:
	ATerHitColorActor();
	static ATerHitColorActor* GetOrCreate(UWorld* World, UTerHitColorProfile* Profile);
	static void SetPreservationActive(UWorld* World, bool bActive);
	void RegisterEffect(UNiagaraComponent* Component);
private:
	friend class FTerHitColorLifecycleTest;
	UPROPERTY() TObjectPtr<UTerHitColorProfile> Profile;
	void Initialize(UTerHitColorProfile* InProfile);
	void SetCaptureActive(bool bActive);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> DepthCapture;
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> ColorCapture;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Composite;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CompositeInstance;
	TArray<TWeakObjectPtr<UNiagaraComponent>> Effects;
	bool bCaptureActive = false;
	bool bExperimentalActive = false;
	TSharedPtr<FTerHitColorPass, ESPMode::ThreadSafe> ExperimentalPass;
	static TSet<TWeakObjectPtr<UWorld>> PreservationWorlds;
	static TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<ATerHitColorActor>> ActiveCaptures;
};
