#include "World/Streaming/TerWorldStreamingLevelState.h"

#include "Engine/LevelStreaming.h"
#include "Engine/World.h"

FName TerWorldStreamingLevelState::GetLevelKey(const ULevelStreaming* Level)
{
	if (!Level)
	{
		return NAME_None;
	}

	return FName(*UWorld::RemovePIEPrefix(Level->GetWorldAssetPackageName()));
}

FTerStreamingGoal TerWorldStreamingLevelState::GetRequestedGoal(const ULevelStreaming* Level)
{
	FTerStreamingGoal Goal;
	if (Level)
	{
		Goal.bLoaded = Level->ShouldBeLoaded();
		Goal.bVisible = Level->GetShouldBeVisibleFlag();
	}

	return Goal;
}

FString TerWorldStreamingLevelState::DescribeLevel(const ULevelStreaming* Level, const FTerStreamingGoal& Goal)
{
	return FString::Printf(
		TEXT("level=%s target(loaded=%d visible=%d) current(loaded=%d visible=%d pending=%d state=%d requestedLoaded=%d requestedVisible=%d)"),
		Level ? *Level->GetWorldAssetPackageName() : TEXT("<missing>"),
		Goal.bLoaded,
		Goal.bVisible,
		Level && Level->IsLevelLoaded(),
		Level && Level->IsLevelVisible(),
		Level && Level->IsStreamingStatePending(),
		Level ? static_cast<int32>(Level->GetLevelStreamingState()) : -1,
		Level && Level->ShouldBeLoaded(),
		Level && Level->GetShouldBeVisibleFlag());
}

bool TerWorldStreamingLevelState::IsLevelReady(const ULevelStreaming* Level, FTerStreamingGoal Goal, FText& Error)
{
	if (Level && Level->ShouldBeAlwaysLoaded())
	{
		Goal.bLoaded = true;
	}

	if (!Level || (Goal.bLoaded && Level->GetLevelStreamingState() == ELevelStreamingState::FailedToLoad))
	{
		Error = FText::FromString(TEXT("Streaming target missing or failed to load: ") + DescribeLevel(Level, Goal));
		return false;
	}

	if (Level->ShouldBeLoaded() != Goal.bLoaded)
	{
		Error = FText::FromString(TEXT("Streaming target rejected its loading goal: ") + DescribeLevel(Level, Goal));
		return false;
	}

	return Level->IsLevelLoaded() == Goal.bLoaded
		&& Level->IsLevelVisible() == Goal.bVisible
		&& !Level->IsStreamingStatePending();
}
