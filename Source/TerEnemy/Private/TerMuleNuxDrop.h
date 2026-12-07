#pragma once

#include "GameFramework/Actor.h"
#include "TerMuleNuxDrop.generated.h"

class USphereComponent;
class UProjectileMovementComponent;

UCLASS()
class ATerMuleNuxDrop : public AActor
{
	GENERATED_BODY()
public:
	ATerMuleNuxDrop();
	void Launch(int32 Value, const FVector& Velocity);
	int32 GetAmount() const { return Amount; }

protected:
	virtual void BeginPlay() override;
	virtual void NotifyActorBeginOverlap(AActor* OtherActor) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UPROPERTY() TObjectPtr<USphereComponent> PickupArea;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Chip;
	UPROPERTY() TObjectPtr<UProjectileMovementComponent> Flight;
	UPROPERTY(ReplicatedUsing=UpdateAppearance) int32 Amount = 0;
	UFUNCTION() void UpdateAppearance();
	UFUNCTION() void Land(const FHitResult& Hit);
};
