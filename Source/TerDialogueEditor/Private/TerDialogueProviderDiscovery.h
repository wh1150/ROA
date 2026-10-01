#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"

struct FTerDialogueProviderCandidate
{
	FName ProviderId;
	TSoftClassPtr<UObject> ProviderClass;
	FSoftObjectPath SourceAsset;
	bool bRegistered = false;
};

/** Builds the provider list shown by Dialogue format-binding dropdowns. */
class FTerDialogueProviderDiscovery
{
public:
	/** Returns configured providers plus compatible Blueprint classes found by the Asset Registry. */
	static void GetProviderCandidates(TArray<FTerDialogueProviderCandidate>& OutCandidates);

	/** Persists an auto-discovered Blueprint in Project Settings > Game > Ter Dialogue. */
	static bool RegisterDiscoveredProvider(
		FName ProviderId,
		const TSoftClassPtr<UObject>& ProviderClass,
		FText& OutError);
};
