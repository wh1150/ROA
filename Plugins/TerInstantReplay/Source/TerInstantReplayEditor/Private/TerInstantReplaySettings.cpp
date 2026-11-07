#include "TerInstantReplaySettings.h"

#include "Misc/Paths.h"

UTerInstantReplaySettings::UTerInstantReplaySettings()
{
    SaveDirectory.Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("TerInstantReplay"));
}

FName UTerInstantReplaySettings::GetCategoryName() const
{
    return TEXT("General");
}

void UTerInstantReplaySettings::PostInitProperties()
{
    Super::PostInitProperties();

    EstimatedDiskUsageMB = CalculateBufferBudget(BufferLengthSeconds, BitrateMbps).EstimatedMegabytes;
}

void UTerInstantReplaySettings::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
    EstimatedDiskUsageMB = CalculateBufferBudget(BufferLengthSeconds, BitrateMbps).EstimatedMegabytes;

    Super::PostEditChangeProperty(PropertyChangedEvent);
}

FTerInstantReplayBufferBudget UTerInstantReplaySettings::CalculateBufferBudget(int32 LengthSeconds, int32 MegabitsPerSecond)
{
    FTerInstantReplayBufferBudget Budget;
    Budget.SegmentCount = FMath::Max<int64>(1, LengthSeconds) + 10;
    Budget.EstimatedMegabytes = static_cast<double>(FMath::Max(1, MegabitsPerSecond))
        * static_cast<double>(Budget.SegmentCount) / 8.0;
    return Budget;
}
