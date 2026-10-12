#pragma once

#include "Components/ActorComponent.h"
#include "TerLookAtComponent.generated.h"

class UTerLookAtSourceComponent;

UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerLookAtComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerLookAtComponent();

	void RegisterSource(UTerLookAtSourceComponent* Source);
	void UnregisterSource(UTerLookAtSourceComponent* Source);

	/** Call on the game thread after updating GASP's world-space RootTransform. */
	UFUNCTION(BlueprintCallable, Category="Ter|LookAt")
	void UpdateTarget(FRotator RootRotation);

	UFUNCTION(BlueprintPure, Category="Ter|LookAt")
	AActor* GetLookAtTarget() const;

	UFUNCTION(BlueprintPure, Category="Ter|LookAt")
	bool IsLookAtActive() const;

	UFUNCTION(BlueprintPure, Category="Ter|LookAt")
	FVector GetLookAtLocation() const;

	/** World-space target rotation. Retains the last value while inactive. */
	UFUNCTION(BlueprintPure, Category="Ter|LookAt")
	FRotator GetLookAtRotation() const { return LookAtRotation; }

	/** GASP Aim Offset input: X is root-relative yaw, Y is root-relative pitch, in degrees. */
	UFUNCTION(BlueprintPure, Category="Ter|LookAt")
	FVector2D GetLookAtAimOffset() const { return LookAtAimOffset; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|LookAt", meta=(ClampMin="0.0", Units="cm"))
	float MaxDistance = 1000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|LookAt", meta=(ClampMin="0.0", ClampMax="180.0", Units="deg"))
	float MaxYaw = 45.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|LookAt", meta=(ClampMin="0.0", ClampMax="90.0", Units="deg"))
	float MaxPitch = 30.0f;

private:
	TArray<TWeakObjectPtr<UTerLookAtSourceComponent>> Sources;
	TWeakObjectPtr<UTerLookAtSourceComponent> CurrentSource;
	FRotator LookAtRotation = FRotator::ZeroRotator;
	FVector2D LookAtAimOffset = FVector2D::ZeroVector;
};
