#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerAmbientVolume.generated.h"

class ATerAmbientManager;
class APawn;
class UAudioComponent;
class UBoxComponent;
class USphereComponent;
struct FTerAmbientSoundGroup;

UENUM(BlueprintType)
enum class ETerAmbientVolumeShape : uint8
{
	Box,
	Sphere
};

UCLASS(Abstract, Blueprintable)
class TERGAME_API ATerAmbientVolume : public AActor
{
	GENERATED_BODY()

public:
	ATerAmbientVolume();
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient")
	FName SoundGroup;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient|Shape")
	ETerAmbientVolumeShape Shape = ETerAmbientVolumeShape::Box;

	// Half-lengths in centimeters before actor scale is applied.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient|Shape",
		meta = (EditCondition = "Shape == ETerAmbientVolumeShape::Box", EditConditionHides, ClampMin = "1.0"))
	FVector BoxExtent = FVector(600.0, 350.0, 250.0);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient|Shape",
		meta = (EditCondition = "Shape == ETerAmbientVolumeShape::Sphere", EditConditionHides, ClampMin = "1.0"))
	float SphereRadius = 300.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ambient")
	TObjectPtr<UAudioComponent> Audio;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Ambient|State")
	bool bPlaybackRequested = false;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	friend class ATerAmbientManager;

	void ConfigureSound(const FTerAmbientSoundGroup& Group);
	bool ContainsListener(const APawn& Pawn) const;
	void SetPlaybackRequested(bool bRequested);
	void StopPlayback();
	void UpdateShape(float FalloffAndPadding, bool bEnableTrigger);

	UFUNCTION()
	void OnListenerBeginOverlap(UPrimitiveComponent* Component, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& Hit);

	UFUNCTION()
	void OnListenerEndOverlap(UPrimitiveComponent* Component, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex);

	// Restarts a sound that ended on its own (e.g. a non-looping wave) while playback is still requested.
	UFUNCTION()
	void OnAudioFinished();

	UPROPERTY(VisibleAnywhere, Category = "Ambient|Shape")
	TObjectPtr<UBoxComponent> Box;

	UPROPERTY(VisibleAnywhere, Category = "Ambient|Shape")
	TObjectPtr<USphereComponent> Sphere;

	UPROPERTY(Transient)
	TWeakObjectPtr<ATerAmbientManager> Manager;

	FTimerHandle StopTimer;
	float FadeInTime = 0.0f;
	float FadeOutTime = 0.0f;
};
