#pragma once

#include "CoreMinimal.h"
#include "Items/TerItemGrant.h"
#include "UObject/Interface.h"
#include "TerDeathDropSource.generated.h"

class AActor;
class ATerEnemySpawner;
class ATerItemPickupActor;
class USceneComponent;

USTRUCT()
struct TERGAME_API FTerPendingDrop
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TArray<FTerItemGrant> Items;

	UPROPERTY(Transient)
	TSubclassOf<ATerItemPickupActor> PickupClass;

	TWeakObjectPtr<ATerEnemySpawner> Spawner;
	FTransform DeathTransform = FTransform::Identity;
};

TERGAME_API ATerItemPickupActor* ReleaseDeathDrop(AActor* Source, USceneComponent* AnchorComponent, FName SocketName);

UINTERFACE(meta=(CannotImplementInterfaceInBlueprint))
class TERGAME_API UTerDeathDropSource : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API ITerDeathDropSource
{
	GENERATED_BODY()

public:
	virtual void SetPendingDrop(const FTerPendingDrop& Drop) = 0;

private:
	friend TERGAME_API ATerItemPickupActor* ReleaseDeathDrop(AActor* Source, USceneComponent* AnchorComponent, FName SocketName);

	virtual FTerPendingDrop ConsumePendingDrop() = 0;
};
