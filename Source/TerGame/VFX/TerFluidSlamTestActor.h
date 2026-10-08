#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerFluidSlamTestActor.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class UNiagaraDataChannelAsset;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture;
class UTextureRenderTarget2D;

/** Test-map controller for a FluidNinja slam: push, erase, suppress source, recover. */
UCLASS(Blueprintable)
class TERGAME_API ATerFluidSlamTestActor : public AActor
{
	GENERATED_BODY()

public:
	ATerFluidSlamTestActor();
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintCallable, Category="Ter|Fluid Slam")
	void TriggerSlam();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam")
	TObjectPtr<AActor> NinjaLiveActor;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam")
	TObjectPtr<UNiagaraSystem> PushSystem;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam")
	TObjectPtr<UNiagaraDataChannelAsset> InputChannel;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam")
	TObjectPtr<UMaterialInterface> DensityInputMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam", meta=(ClampMin="10"))
	float MaxRadius = 400.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam", meta=(ClampMin="0.05"))
	float ExpansionTime = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam", meta=(ClampMin="0"))
	float HoldTime = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam", meta=(ClampMin="0.1"))
	float RecoveryTime = 2.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam", meta=(ClampMin="1"))
	float EdgeWidth = 100.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam")
	bool bAutoRepeat = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam", meta=(ClampMin="0"))
	float InitialDelay = 3.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Fluid Slam", meta=(ClampMin="3"))
	float RepeatInterval = 7.0f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Ter|Fluid Slam")
	float SlamAge = -1.0f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Ter|Fluid Slam")
	float Suppression = 0.0f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Ter|Fluid Slam")
	TObjectPtr<UTextureRenderTarget2D> DensityRenderTarget;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool InitializeFluid();
	void UpdateDensityInput(float Radius, float Strength);
	void WriteEraser(float Radius, float Strength, float DeltaSeconds);
	void ApplyInputBindings();

	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> NinjaComponent;
	UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> PushComponent;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DensityMID;
	UPROPERTY(Transient) TObjectPtr<UTexture> OriginalInputTexture;
	FVector SimCenter = FVector::ZeroVector;
	FVector SimSize = FVector(3200,3200,400);
	FVector SlamCenter = FVector::ZeroVector;
	float Elapsed = 0.0f;
	float NextSlamTime = 0.0f;
	int32 OriginalDensityFilter = 2;
	bool bInitialized = false;
};
