#pragma once

#include "CoreMinimal.h"

/** Game-thread lease shared by nested publications, exclusive across processes. */
class NKMLOCALIZATIONEDITOR_API FNKMLocalizationTargetLock
{
public:
	~FNKMLocalizationTargetLock();
	bool Acquire(FString& Error, bool bRecoverInterrupted = true);
	void Release();
	FString GetJournalRoot() const;
	static bool Recover(FString& Error, bool bRestoreUnknownFiles = false);

private:
	struct FLease;
	TSharedPtr<FLease> Lease;
};
