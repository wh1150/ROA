#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"

struct FNKMDialogueProviderCandidate
{
	FName ProviderId;
	TSoftClassPtr<UObject> ProviderClass;
	FSoftObjectPath SourceAsset;
	bool bRegistered = false;
};

/** Builds the provider list shown by Dialogue format-binding dropdowns. */
class FNKMDialogueProviderDiscovery
{
public:
	/** Returns configured providers plus compatible Blueprint classes found by the Asset Registry. */
	static void GetProviderCandidates(TArray<FNKMDialogueProviderCandidate>& OutCandidates);

	/** Persists an auto-discovered Blueprint in Project Settings > Game > NKM Dialogue. */
	static bool RegisterDiscoveredProvider(
		FName ProviderId,
		const TSoftClassPtr<UObject>& ProviderClass,
		FText& OutError);
};
