#pragma once

#include "CoreMinimal.h"

class ULevelStreaming;

/** Loaded/visible pair of one streaming target: either a goal to reach or a state that was requested. */
struct FTerStreamingGoal
{
	bool bLoaded = false;
	bool bVisible = false;

	bool operator==(const FTerStreamingGoal& Other) const = default;
};

/** Level streaming helpers shared by the explicit target path and the volume takeover path. */
namespace TerWorldStreamingLevelState
{
	/** Package name without the PIE prefix. The same key identifies a level in every streaming container. */
	FName GetLevelKey(const ULevelStreaming* Level);

	/** What the level is currently asked to do, not what it has finished doing. */
	FTerStreamingGoal GetRequestedGoal(const ULevelStreaming* Level);

	FString DescribeLevel(const ULevelStreaming* Level, const FTerStreamingGoal& Goal);

	/** A non-empty Error means the level can never reach the goal; false with an empty Error means "not yet". */
	bool IsLevelReady(const ULevelStreaming* Level, FTerStreamingGoal Goal, FText& Error);
}
