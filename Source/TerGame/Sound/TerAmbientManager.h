#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerAmbientManager.generated.h"

class AGameModeBase;
class APawn;
class APlayerController;
class ATerAmbientVolume;
class USoundBase;
class USoundClass;

USTRUCT(BlueprintType)
struct FTerAmbientSoundGroup
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambient")
	TObjectPtr<USoundBase> Sound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambient", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float Volume = 1.0f;

	// Distance in centimeters beyond the box or sphere before the sound reaches silence.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambient", meta = (ClampMin = "0.0", Units = "cm"))
	float FalloffDistance = 1200.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambient", meta = (ClampMin = "0.0", Units = "s"))
	float FadeInTime = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambient", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutTime = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambient")
	int32 Priority = 0;
};

UCLASS(Abstract, Blueprintable)
class TERGAME_API ATerAmbientManager : public AActor
{
	GENERATED_BODY()

public:
	ATerAmbientManager();

	// Volumes with the same Sound Group read this entry when their level loads.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient")
	TMap<FName, FTerAmbientSoundGroup> SoundGroups;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient", meta = (ClampMin = "1"))
	int32 MaxConcurrentVolumes = 8;

	// Extra trigger reach accounts for the distance between pawn and third-person listener.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient", meta = (ClampMin = "0.0", Units = "cm"))
	float ActivationPadding = 450.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ambient")
	TObjectPtr<USoundClass> SoundClass;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	friend class ATerAmbientVolume;

	void RegisterVolume(ATerAmbientVolume& Volume);
	void UnregisterVolume(ATerAmbientVolume& Volume);
	void OnVolumeOverlapChanged(ATerAmbientVolume& Volume, const AActor* OtherActor);
	void OnPlayerLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);
	void SetListenerController(APlayerController* Controller);
	void UpdatePlayback();

	UFUNCTION()
	void OnListenerPawnChanged(APawn* OldPawn, APawn* NewPawn);

	UPROPERTY(Transient)
	TSet<TObjectPtr<ATerAmbientVolume>> RegisteredVolumes;

	UPROPERTY(Transient)
	TSet<TObjectPtr<ATerAmbientVolume>> NearbyVolumes;

	UPROPERTY(Transient)
	TWeakObjectPtr<APlayerController> ListenerController;

	UPROPERTY(Transient)
	TWeakObjectPtr<APawn> ListenerPawn;

	bool bShuttingDown = false;
};
