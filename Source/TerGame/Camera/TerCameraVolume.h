#pragma once

#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "TerCameraVolume.generated.h"

class APawn;
class UBoxComponent;
class UCameraComponent;
class UPrimitiveComponent;
class USceneComponent;
class UTerCameraMode;

/** Level trigger that requests one fixed-priority camera mode for an overlapping local player pawn. */
UCLASS(Blueprintable)
class TERGAME_API ATerCameraVolume : public AActor
{
	GENERATED_BODY()

public:
	ATerCameraVolume();
	virtual void GetActorEyesViewPoint(FVector& OutLocation, FRotator& OutRotation) const override;

protected:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComponent, int32 OtherBodyIndex);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera Volume")
	TObjectPtr<USceneComponent> SceneRoot;

	/** Inactive runtime component used as both the editor preview and the anchor transform. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera Volume|Preview")
	TObjectPtr<UCameraComponent> PreviewCamera;

	/** Trigger bounds can be positioned independently from the preview camera anchor. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera Volume")
	TObjectPtr<UBoxComponent> TriggerVolume;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Camera Volume")
	TSubclassOf<UTerCameraMode> ModeClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Camera Volume", meta=(Categories="Ter.Camera.Profile"))
	FGameplayTag ProfileTag;

private:
	void PushRequest(APawn* Pawn);
	void RemoveRequest(APawn* Pawn);
};
