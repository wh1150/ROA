#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationTypes.h"
#include "NKMLocalizationRecordProvider.h"
#include "NKMStringTableSynchronizer.h"

struct FNKMTextAuthoringSession
{
	FNKMTextBindingProfile Profile;
	FNKMLocalizationDocument Document;
	TArray<FNKMLocalizationRecord> Records;
	FString SourcePath;
	FString OriginalJson;
	FString ProfileSnapshot;
	bool bSourceExisted = false;
	bool bRecoveryRequired = false;
};

/** Editor-only Profile + ID + Field authoring. Drafts are never gather inputs. */
class NKMLOCALIZATIONEDITOR_API FNKMTextAuthoring
{
public:
	static bool Open(FName ProfileName, FNKMTextAuthoringSession& Session, FNKMLocalizationResult& Result);
	static bool Reconcile(FNKMTextAuthoringSession& Session, FNKMLocalizationResult& Result);
	static bool ImportSourceColumns(FNKMTextAuthoringSession& Session, const TMap<FName, FName>& Columns,
		bool bOverwrite, int32& Changed, FNKMLocalizationResult& Result);
	static FString DraftPath(const FNKMTextAuthoringSession& Session);
	static bool SaveDraft(const FNKMTextAuthoringSession& Session, FNKMLocalizationResult& Result);
	static bool RestoreDraft(FNKMTextAuthoringSession& Session, FNKMLocalizationResult& Result);
	static bool MakePublishedDocument(const FNKMTextAuthoringSession& Session, FNKMLocalizationDocument& Document, FNKMLocalizationResult& Result);
	static bool Publish(FNKMTextAuthoringSession& Session, FString& BackupRoot, FNKMLocalizationResult& Result);
#if WITH_DEV_AUTOMATION_TESTS
	static bool PublishWithSyncForTesting(FNKMTextAuthoringSession& Session, FString& BackupRoot, FNKMLocalizationResult& Result,
		TFunctionRef<bool(const FNKMLocalizationDocument&, TArray<FNKMStringTableDiff>&, FNKMLocalizationResult&)> Sync);
#endif
private:
	static bool PublishInternal(FNKMTextAuthoringSession& Session, FString& BackupRoot, FNKMLocalizationResult& Result,
		TFunctionRef<bool(const FNKMLocalizationDocument&, TArray<FNKMStringTableDiff>&, FNKMLocalizationResult&)> Sync);
};
