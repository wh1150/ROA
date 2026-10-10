#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "NKMLocalizationTargetLock.h"

/** A game-thread publication journal. Restores only explicitly captured files/assets on failure. */
class NKMLOCALIZATIONEDITOR_API FNKMLocalizationPublishTransaction
{
public:
	~FNKMLocalizationPublishTransaction();
	/** Acquire the target before inspecting/loading assets or launching a child. */
	bool Begin(FString& OutError);
	bool CaptureFile(const FString& Filename, FString& OutError, bool bGuardExternalChanges = false);
	/** Mark only known commandlet outputs as our writes; other files remain protected inputs. */
	bool RecordFileWrites(const TArray<FString>& Extensions, FString& OutError);
	bool RecordFileWrite(const FString& Filename, FString& OutError, const TArray<uint8>* WrittenBytes = nullptr);
	bool ForwardFileWrites(FNKMLocalizationPublishTransaction& Parent, FString& OutError) const;
	bool CaptureAsset(UObject* Asset, bool bNewAsset, FString& OutError);
	bool Commit(FString* OutError = nullptr);
	bool Rollback(FString& OutError);
	/** Persist child identity before allowing it to write any target outputs. */
	bool SetChildProcess(uint32 ProcessId, FString& OutError);
	/** Exact before/after blobs remain in the journal after commit for explicit recovery. */
	const FString& GetJournalPath() const { return JournalPath; }

private:
	struct FFileSnapshot
	{
		FString Path;
		TArray<uint8> Bytes;
		bool bExisted = false;
		bool bGuardExternalChanges = false;
		bool bExpectedExists = false;
		TArray<uint8> ExpectedBytes;
		bool bWritten = false;
		FString BeforeBlob;
		FString ExpectedBlob;
	};
	struct FAssetSnapshot
	{
		TStrongObjectPtr<UObject> Asset;
		TArray<uint8> Bytes;
		TMap<FName, FString> Metadata;
		bool bNew = false;
		bool bDirty = false;
	};
	TArray<FFileSnapshot> Files;
	TArray<FAssetSnapshot> Assets;
	bool bCommitted = false;
	FNKMLocalizationTargetLock TargetLock;
	FString JournalPath;
	FString StartedAt;
	FString TargetName;
	uint32 ChildProcessId = 0;
	bool PersistJournal(const FString& State, FString& OutError) const;
};
