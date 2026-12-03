#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"
#include "UObject/Interface.h"
#include "TerLockOnTarget.generated.h"

/** Additional aim point. NAME_None is reserved for the implicit default point. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerLockOnPointDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="LockOn")
	FName PointId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="LockOn", meta=(GetOptions="GetLockOnSocketNameOptions"))
	FName SocketOrBoneName;

	/** Optional armor requirement: the point is available only while this entry is valid and has armor remaining. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="LockOn")
	FName ArmorEntryId;
};

UINTERFACE(meta=(CannotImplementInterfaceInBlueprint))
class TERGAME_API UTerLockOnTarget : public UInterface
{
	GENERATED_BODY()
};

/**
 * Minimal capability required by the player lock-on system.
 * Player lock-on searches only APawn candidates; non-Pawn implementers cannot be acquired or switched to.
 */
class TERGAME_API ITerLockOnTarget
{
	GENERATED_BODY()

public:
	/** Current default world pivot, independent of death/lock-on eligibility and selected extra points. */
	virtual FVector GetDefaultLockOnPivotLocation() const = 0;

	/** Returns false while this object must not be acquired or retained as a lock-on target. */
	virtual bool TryGetLockOnLocation(FVector& OutLocation) const = 0;

	/** Additional points owned by the target. The implicit default is not stored in this list. */
	virtual TConstArrayView<FTerLockOnPointDefinition> GetLockOnPoints() const { return {}; }

	/** Resolve a non-None authored point; false means it is currently unavailable. */
	virtual bool TryGetLockOnPointLocation(FName PointId, FVector& OutLocation) const { return false; }

	/** Optional melee auto-aim point for this attacker. False keeps the lock-on pivot; must not change state. */
	virtual bool TryGetAttackAimLocation(const AActor* Attacker, FVector& OutLocation) const { return false; }

	/** Called once when an attack commits to aiming at this target. */
	virtual void CommitAttackAim(const AActor* Attacker) {}
};
