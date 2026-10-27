#include "World/Progress/TerWorldProgressSubsystem.h"

#include "World/Progress/TerGlobalWorldProgressSubsystem.h"

bool UTerWorldProgressSubsystem::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	if (!IsProgressReady())
	{
		OutError = TEXT("World progress is not ready.");
		return false;
	}
	return GetGlobalProgress()->CaptureSaveData(OutDataJson, OutError);
}
