#include "TerDialogueLocalizationAdapter.h"
#include "NKMLocalizationOneClickPipeline.h"

#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "NKMLocalizationSettings.h"
#include "NKMTextRef.h"
#include "HAL/FileManager.h"
#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "ISourceControlState.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMLocalizationSourceWriter.h"
#include "NKMStringTableSynchronizer.h"
#include "NKMLocalizationPublishTransaction.h"
#include "NKMLocalizationTextIndex.h"
#include "SourceControlOperations.h"

namespace TerDialogueLocalizationAdapterPrivate
{
	bool PrepareFileForWrite(const FString& Path, FString& OutError)
	{
		if (!IFileManager::Get().FileExists(*Path) || !IFileManager::Get().IsReadOnly(*Path))
		{
			return true;
		}
		ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
		if (Provider.IsEnabled())
		{
			const FSourceControlStatePtr State = Provider.GetState(Path, EStateCacheUsage::ForceUpdate);
			if (State.IsValid() && State->CanCheckout()
				&& Provider.Execute(ISourceControlOperation::Create<FCheckOut>(), Path) == ECommandResult::Succeeded
				&& !IFileManager::Get().IsReadOnly(*Path))
			{
				return true;
			}
		}
		OutError = FString::Printf(TEXT("'%s' is read-only. Check it out in source control before synchronizing localization."), *Path);
		return false;
	}

	FString ResolveProjectPath(const FString& Path)
	{
		const FString ProjectDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
		FString Resolved = FPaths::IsRelative(Path)
			? FPaths::ConvertRelativePathToFull(ProjectDirectory, Path)
			: FPaths::ConvertRelativePathToFull(Path);
		FPaths::NormalizeFilename(Resolved);
		FPaths::CollapseRelativeDirectories(Resolved);
		return Resolved;
	}

	FString DiagnosticsToString(const FNKMLocalizationResult& Result)
	{
		TArray<FString> Messages;
		for (const FNKMLocalizationDiagnostic& Diagnostic : Result.Diagnostics)
		{
			Messages.Add(FString::Printf(
				TEXT("%s: %s [table=%s key=%s]"),
				*Diagnostic.Code,
				*Diagnostic.Message,
				*Diagnostic.TableId,
				*Diagnostic.Key));
		}
		return FString::Join(Messages, TEXT("; "));
	}

	FNKMLocalizationTable* FindTable(FNKMLocalizationDocument& Document, const FName Domain)
	{
		return Document.Tables.FindByPredicate(
			[Domain](const FNKMLocalizationTable& Table)
			{
				return Table.Id.Equals(Domain.ToString(), ESearchCase::CaseSensitive);
			});
	}
}

bool FTerDialogueLocalizationAdapter::Sync(
	const FTerDialogueRuleSet& RuleSet,
	const TArray<FTerDialogueCompileOutput>& CompileOutputs,
	const bool bSyncStringTableAssets,
	FString& OutError,
	FNKMLocalizationPublishTransaction* Transaction)
{
	if (FNKMLocalizationOneClickPipelineTask::IsRunning())
	{ OutError = TEXT("Wait for Build All Localization before synchronizing Dialogue texts."); return false; }
	FNKMLocalizationPublishTransaction LocalTransaction;
	FNKMLocalizationPublishTransaction& Publication = Transaction ? *Transaction : LocalTransaction;
	if (!Publication.Begin(OutError)) { return false; }
	TMap<FName, FString> SourceByDialogue;
	for (const FTerDialogueCompileOutput& Output : CompileOutputs)
	{
		if (SourceByDialogue.Contains(Output.DialogueId))
		{
			OutError = TEXT("Multiple sources define DialogueId '") + Output.DialogueId.ToString() + TEXT("'.");
			return false;
		}
		SourceByDialogue.Add(Output.DialogueId, Output.SourcePath);
	}
	TSet<FString> ProcessedSourcePaths;
	for (const FTerDialogueRule& Rule : RuleSet.Rules)
	{
		const FString SourcePath =
			TerDialogueLocalizationAdapterPrivate::ResolveProjectPath(Rule.LocalizationSourcePath);
		if (ProcessedSourcePaths.Contains(SourcePath))
		{
			continue;
		}
		ProcessedSourcePaths.Add(SourcePath);

		FNKMLocalizationDocument Document;
		FNKMLocalizationResult LocalizationResult;
		if (IFileManager::Get().FileExists(*SourcePath) && !FNKMLocalizationSourceReader::LoadFile(
			SourcePath, FNKMLocalizationSourceContext(), Document, LocalizationResult))
		{
			OutError = TerDialogueLocalizationAdapterPrivate::DiagnosticsToString(LocalizationResult);
			return false;
		}
		if (!IFileManager::Get().FileExists(*SourcePath))
		{
			const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
			Document.Target = Settings->LocalizationTargetName;
			Document.NativeCulture = Settings->NativeCulture;
		}

		for (const FTerDialogueRule& SourceRule : RuleSet.Rules)
		{
			if (!TerDialogueLocalizationAdapterPrivate::ResolveProjectPath(
				SourceRule.LocalizationSourcePath).Equals(SourcePath, ESearchCase::IgnoreCase))
			{
				continue;
			}

			FNKMLocalizationTable* Table =
				TerDialogueLocalizationAdapterPrivate::FindTable(Document, SourceRule.LocalizationDomain);
			if (!Table)
			{
				FName RuntimeTableId;
				if (!FNKMTextRef::ResolveTableId(SourceRule.LocalizationDomain, RuntimeTableId))
				{
					OutError = FString::Printf(TEXT("Cannot resolve localization table '%s'."), *SourceRule.LocalizationDomain.ToString());
					return false;
				}
				Table = &Document.Tables.AddDefaulted_GetRef();
				Table->Id = SourceRule.LocalizationDomain.ToString();
				Table->AssetPath = FPackageName::ObjectPathToPackageName(RuntimeTableId.ToString());
			}

			TMap<FString, int32> EntryIndexByKey;
			for (int32 EntryIndex = 0; EntryIndex < Table->Entries.Num(); ++EntryIndex)
			{
				if (EntryIndexByKey.Contains(Table->Entries[EntryIndex].Key))
				{
					OutError = FString::Printf(
						TEXT("Localization table '%s' contains duplicate key '%s'."),
						*Table->Id,
						*Table->Entries[EntryIndex].Key);
					return false;
				}
				EntryIndexByKey.Add(Table->Entries[EntryIndex].Key, EntryIndex);
			}

			TSet<FString> CompiledDialogueIds;
			TSet<FString> EmittedKeys;
			for (const FTerDialogueCompileOutput& Output : CompileOutputs)
			{
				if (Output.RuleId != SourceRule.Id)
				{
					continue;
				}
				if (Output.Result == ETerDialogueCompileResult::Failed || Output.DialogueId.IsNone())
				{
					OutError = FString::Printf(
						TEXT("Cannot synchronize localization for failed dialogue '%s'."),
						*Output.SourcePath);
					return false;
				}
				CompiledDialogueIds.Add(Output.DialogueId.ToString());

				for (const FTerDialogueLocalizationSourceRecord& Record : Output.LocalizationRecords)
				{
					const FString Key = Record.TextId.ToString();
					if (Record.bSpeakerDisplayName && Record.Domain == SourceRule.LocalizationDomain)
					{
						// Shared speaker names are initialized once, then authored in Localization.
						// They are not owned/pruned by any individual Dialogue source.
						if (!EntryIndexByKey.Contains(Key))
						{
							auto& NameEntry = Table->Entries.AddDefaulted_GetRef();
							NameEntry.Key = Key;
							NameEntry.SourceString = Record.Source;
							NameEntry.MetaData.Add(TEXT("SpeakerId"), Record.SpeakerId.ToString());
							NameEntry.MetaData.Add(TEXT("Kind"), TEXT("SpeakerDisplayName"));
							EntryIndexByKey.Add(Key, Table->Entries.Num() - 1);
						}
						continue;
					}
					if (Record.Domain != SourceRule.LocalizationDomain || EmittedKeys.Contains(Key))
					{
						OutError = FString::Printf(
							TEXT("Dialogue localization key '%s' is duplicated or targets the wrong table."),
							*Key);
						return false;
					}
					EmittedKeys.Add(Key);

					int32* ExistingIndex = EntryIndexByKey.Find(Key);
					FString SourceIdentity = Output.SourcePath;
					FPaths::MakePathRelativeTo(SourceIdentity, *FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()));
					if (ExistingIndex)
					{
						const FNKMLocalizationEntry& Existing = Table->Entries[*ExistingIndex];
						const FString* Owner = Existing.MetaData.Find(TEXT("DialogueId"));
						const FString* OwnerSource = Existing.MetaData.Find(TEXT("DialogueSource"));
						if (!Owner || *Owner != Record.DialogueId.ToString()
							|| (OwnerSource && *OwnerSource != SourceIdentity
								&& IFileManager::Get().FileExists(*TerDialogueLocalizationAdapterPrivate::ResolveProjectPath(*OwnerSource))))
						{
							OutError = FString::Printf(TEXT("Localization key '%s::%s' belongs to another source; synchronization was cancelled."), *Table->Id, *Key);
							return false;
						}
					}
					FNKMLocalizationEntry* Entry = ExistingIndex
						? &Table->Entries[*ExistingIndex]
						: &Table->Entries.AddDefaulted_GetRef();
					if (!ExistingIndex)
					{
						Entry->Key = Key;
						EntryIndexByKey.Add(Key, Table->Entries.Num() - 1);
					}
					Entry->SourceString = Record.Source;
					Entry->MetaData.Remove(TEXT("FormatArgumentTypes"));
					if (!Record.ArgumentTypes.IsEmpty()) { Entry->MetaData.Add(TEXT("FormatArgumentTypes"), FNKMTextFormatValidator::WriteArgumentTypes(Record.ArgumentTypes)); }
					Entry->MetaData.Remove(TEXT("BeatId"));
					Entry->MetaData.Remove(TEXT("EmotionTag"));
					Entry->MetaData.Add(TEXT("DialogueId"), Record.DialogueId.ToString());
					Entry->MetaData.Add(TEXT("DialogueSource"), SourceIdentity);
					Entry->MetaData.Add(TEXT("NodeId"), Record.NodeId.ToString());
					if (Record.SpeakerId.IsNone())
					{
						Entry->MetaData.Remove(TEXT("SpeakerId"));
					}
					else
					{
						Entry->MetaData.Add(TEXT("SpeakerId"), Record.SpeakerId.ToString());
					}
					if (Record.ChoiceId.IsNone())
					{
						Entry->MetaData.Remove(TEXT("ChoiceId"));
					}
					else
					{
						Entry->MetaData.Add(TEXT("ChoiceId"), Record.ChoiceId.ToString());
					}
				}
			}

			Table->Entries.RemoveAll(
				[&CompiledDialogueIds, &EmittedKeys](const FNKMLocalizationEntry& Entry)
				{
					const FString* DialogueId = Entry.MetaData.Find(TEXT("DialogueId"));
					return DialogueId
						&& CompiledDialogueIds.Contains(*DialogueId)
						&& !EmittedKeys.Contains(Entry.Key);
				});
		}

		if (!Publication.CaptureFile(SourcePath, OutError)
			|| !Publication.CaptureFile(SourcePath + TEXT(".bak"), OutError)
			|| !TerDialogueLocalizationAdapterPrivate::PrepareFileForWrite(SourcePath, OutError)
			|| !FNKMLocalizationSourceWriter::SaveStructuredJson(
			SourcePath, Document, LocalizationResult))
		{
			if (OutError.IsEmpty())
			{
				OutError = TerDialogueLocalizationAdapterPrivate::DiagnosticsToString(LocalizationResult);
			}
			return false;
		}
		if (!Publication.RecordFileWrite(SourcePath, OutError) || !Publication.RecordFileWrite(SourcePath + TEXT(".bak"), OutError)) { return false; }
		if (bSyncStringTableAssets)
		{
			// A table may contain keys from additional registered authoring files.
			// Merge those owners before saving so one Dialogue compile cannot erase their keys.
			FNKMLocalizationDocument Merged;
			if (!FNKMLocalizationTextIndexBuilder::MergeRegisteredSource(SourcePath, Document, Merged, LocalizationResult))
			{
				OutError = TerDialogueLocalizationAdapterPrivate::DiagnosticsToString(LocalizationResult);
				return false;
			}
			TArray<FNKMStringTableDiff> Diffs;
			if (!FNKMStringTableSynchronizer::Sync(Merged, Diffs, LocalizationResult, &Publication))
			{
				OutError = TerDialogueLocalizationAdapterPrivate::DiagnosticsToString(LocalizationResult);
				return false;
			}
		}
	}

	return LocalTransaction.Commit(&OutError);
}
