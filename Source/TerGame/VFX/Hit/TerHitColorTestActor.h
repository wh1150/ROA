#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerHitColorTestActor.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class USceneCaptureComponent2D;
class UPostProcessComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTextureRenderTarget2D;

// Opt-in, single-view experiment. Only levels containing this actor change their selected hit.
UCLASS(NotBlueprintable)
class TERGAME_API ATerHitColorTestActor : public AActor
{
	GENERATED_BODY()
public:
	ATerHitColorTestActor();
	static ATerHitColorTestActor* FindForSystem(UWorld* World, const UNiagaraSystem* System);
	UNiagaraSystem* GetCaptureSystem() const { return CaptureSystem; }
	void RegisterEffect(UNiagaraComponent* Component);

	UPROPERTY(EditAnywhere, Category="Hit Color Test") bool bEnableExperiment = true;
	UPROPERTY(EditAnywhere, Category="Hit Color Test") TObjectPtr<UNiagaraSystem> OriginalSystem;
	UPROPERTY(EditAnywhere, Category="Hit Color Test") TObjectPtr<UNiagaraSystem> CaptureSystem;
	UPROPERTY(EditAnywhere, Category="Hit Color Test") TObjectPtr<UMaterialInterface> CompositeMaterial;
	// The isolated capture materials reference this depth target; do not share across concurrent views.
	UPROPERTY(EditAnywhere, Category="Hit Color Test") TObjectPtr<UTextureRenderTarget2D> DepthTarget;
	UPROPERTY(EditAnywhere, Category="Hit Color Test") TObjectPtr<UTextureRenderTarget2D> ColorTarget;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> DepthCapture;
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> ColorCapture;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Composite;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CompositeInstance;
	TArray<TWeakObjectPtr<UNiagaraComponent>> Effects;
	static TMap<TWeakObjectPtr<UWorld>, TWeakObjectPtr<ATerHitColorTestActor>> ActiveTests;
};
