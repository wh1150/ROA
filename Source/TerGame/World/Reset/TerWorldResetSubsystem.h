#pragma once

#include "Subsystems/WorldSubsystem.h"
#include "World/Reset/TerWorldResetTypes.h"
#include "TerWorldResetSubsystem.generated.h"

/** Dispatches world-local resets. Callers own the covered-screen and player-readiness barriers. */
UCLASS(BlueprintType)
class TERGAME_API UTerWorldResetSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

	/** Invoke after the screen is covered, successful load application and new-player initialization. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|World Reset")
	bool RequestWorldReset(ETerWorldResetReason Reason);

private:
	bool bDispatchingReset = false;
};
