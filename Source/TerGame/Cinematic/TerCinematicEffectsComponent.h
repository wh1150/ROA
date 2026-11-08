#pragma once

#include "Components/ActorComponent.h"
#include "TerCinematicEffectsComponent.generated.h"

class UMaterialParameterCollection;
class UMeshComponent;
struct FStreamableHandle;

/** Sequencer-owned per-actor effects. Playback, cameras and post processing belong to the sequence. */
UCLASS(Blueprintable, ClassGroup=(Rendering), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerCinematicEffectsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerCinematicEffectsComponent();

	UFUNCTION(BlueprintCallable, Category="Cinematic Effects")
	virtual void SetCinematicMaskEnabled(bool bEnabled);

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Sequencer restores this property through the setter when its section uses Restore State. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Interp, BlueprintSetter=SetCinematicMaskEnabled, Category="Cinematic Effects")
	bool bCinematicMaskEnabled = false;

	/** Must match the sequence's post-process material and title stencil. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Cinematic Effects", meta=(ClampMin="0", ClampMax="255"))
	int32 MaskStencil = 246;

	/** Optional. Preloaded asynchronously on registration, including editor preview worlds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cinematic Effects")
	TSoftObjectPtr<UMaterialParameterCollection> WaveOriginCollection;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cinematic Effects")
	FName WaveOriginParameter = TEXT("WaveOriginWorld");

private:
	void PreloadWaveOriginCollection();
	void WriteWaveOrigin();
	void RestoreMask();
	void ReleaseResources();

	TSharedPtr<FStreamableHandle> CollectionLoad;
	TWeakObjectPtr<UMeshComponent> MaskedMesh;
	FVector WaveOrigin = FVector::ZeroVector;
	int32 PreviousStencil = 0;
	bool bPreviousCustomDepth = false;
	bool bEffectsActive = false;
};
