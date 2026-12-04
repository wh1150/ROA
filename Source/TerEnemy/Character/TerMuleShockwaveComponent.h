#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "TerMuleShockwaveComponent.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;

/** Timing and size of the MULE blast shockwave: the air first pulls in around the blast, then is shoved outward. */
USTRUCT(BlueprintType)
struct TERENEMY_API FTerMuleShockwaveSettings
{
	GENERATED_BODY()

	/** Multiplies the whole timeline (2 = twice as fast). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.05")) float PlayRate = 1.0f;
	/** Air pulled in toward the blast. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.01", Units="s")) float CompressTime = 0.08f;
	/** Air shoved outward until the ring fades. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.05", Units="s")) float ExpandTime = 0.38f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", Units="cm")) float StartRadius = 500.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", Units="cm")) float CompressRadius = 300.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", Units="cm")) float EndRadius = 2400.0f;
	/** Ring normal bend while compressing (negative pulls the background inward). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float CompressBend = -1.8f;
	/** Ring normal bend while pushing out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float PushBend = 2.6f;
	/** Index of refraction at full strength (1 = no distortion). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) float Strength = 2.6f;

	float GetDuration() const { return (FMath::Max(CompressTime, 0.01f) + FMath::Max(ExpandTime, 0.05f)) / FMath::Max(PlayRate, 0.05f); }
};

/**
 * A camera-facing distortion ring that animates once and removes itself. The ring lives at UV radius 0.4 of a 1m plane,
 * so the component scale sets its world radius.
 */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERENEMY_API UTerMuleShockwaveComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UTerMuleShockwaveComponent();

	/** Starts the wave at the component's current location; Scale multiplies every radius. */
	void Begin(UMaterialInterface* Material, const FTerMuleShockwaveSettings& InSettings, float Scale);

	float GetRingRadius() const { return RingRadius; }
	float GetBend() const { return Bend; }
	float GetStrengthAlpha() const { return StrengthAlpha; }
	bool IsRunning() const { return bRunning; }
	/** Moves the wave forward by DeltaTime (world time); removes the component when it has finished. */
	void Advance(float DeltaTime);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void Evaluate(float Time);
	void FaceCamera();

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Dynamic;
	FTerMuleShockwaveSettings Settings;
	float RadiusScale = 1.0f;
	float Elapsed = 0.0f;
	float RingRadius = 0.0f;
	float Bend = 0.0f;
	float StrengthAlpha = 0.0f;
	bool bRunning = false;
};
