#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerFluidInteractionComponent.generated.h"

class UTerFluidInteractionProfile;
class UTerFluidInteractionReceiverComponent;
class USkeletalMeshComponent;

/** Attack-side endpoint: animation, weapon hits and explosions all call the same function. */
UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerFluidInteractionComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FluidNinja") TObjectPtr<UTerFluidInteractionProfile> DefaultProfile;
	/** Optional explicit override for legacy tests. Leave empty to discover runtime receivers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="FluidNinja") TObjectPtr<AActor> ReceiverActor;
	UFUNCTION(BlueprintCallable, Category="FluidNinja") bool TriggerInteraction(FTransform WorldTransform, UTerFluidInteractionProfile* Profile = nullptr);
	void BeginTrail(const UObject* Source, USkeletalMeshComponent* Mesh, FName SocketName);
	void UpdateTrail(const UObject* Source, USkeletalMeshComponent* Mesh, FName SocketName, UTerFluidInteractionProfile* Profile, float DeltaTime);
	void EndTrail(const UObject* Source);
private:
	struct FTrailSource
	{
		FVector ImpactPoint = FVector::ZeroVector;
		FGuid InteractionId = FGuid::NewGuid();
		bool bHasImpactPoint = false;
	};
	// Notify assets are shared; each actor owns its fixed impact point and effect ID.
	TMap<TWeakObjectPtr<const UObject>, FTrailSource> TrailSamples;
};
