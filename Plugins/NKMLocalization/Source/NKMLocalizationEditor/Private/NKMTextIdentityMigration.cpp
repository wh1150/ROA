#include "NKMTextIdentityMigration.h"
#include "NKMLocalizationPublishTransaction.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PortableObjectFormatDOM.h"
#include "PortableObjectPipeline.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	void GatherArchiveEntries(const TSharedPtr<FJsonObject>& Node, const FString& Parent,
		TMap<FString, TSharedPtr<FJsonObject>>& Entries, const bool bManifest = false)
	{
		FString Segment;
		Node->TryGetStringField(TEXT("Namespace"), Segment);
		const FString Namespace = Parent.IsEmpty() ? Segment : Segment.IsEmpty() ? Parent : Parent + TEXT(".") + Segment;
		const TArray<TSharedPtr<FJsonValue>>* Children = nullptr;
		if (Node->TryGetArrayField(TEXT("Children"), Children))
		{
			for (const auto& Child : *Children)
			{
				const auto Entry = Child->AsObject();
				FString Key;
				if (!Entry.IsValid()) { continue; }
				if (bManifest)
				{
					const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
					if (Entry->TryGetArrayField(TEXT("Keys"), Keys))
					{
						for (const auto& Context : *Keys)
						{
							if (Context->AsObject().IsValid() && Context->AsObject()->TryGetStringField(TEXT("Key"), Key))
							{ Entries.Add(Namespace + TEXT(",") + Key, Entry); }
						}
					}
				}
				else if (Entry->TryGetStringField(TEXT("Key"), Key)) { Entries.Add(Namespace + TEXT(",") + Key, Entry); }
			}
		}
		if (Node->TryGetArrayField(TEXT("Subnamespaces"), Children))
		{
			for (const auto& Child : *Children)
			{
				if (Child->AsObject().IsValid()) { GatherArchiveEntries(Child->AsObject(), Namespace, Entries, bManifest); }
			}
		}
	}

	TSharedPtr<FJsonObject> FindArchiveNamespace(const TSharedPtr<FJsonObject>& Root, const FString& Namespace)
	{
		TSharedPtr<FJsonObject> Current = Root;
		TArray<FString> Segments;
		Namespace.ParseIntoArray(Segments, TEXT("."));
		for (const FString& Segment : Segments)
		{
			const TArray<TSharedPtr<FJsonValue>>* Existing = nullptr;
			TArray<TSharedPtr<FJsonValue>> Children;
			if (Current->TryGetArrayField(TEXT("Subnamespaces"), Existing)) { Children = *Existing; }
			TSharedPtr<FJsonObject> Found;
			for (const auto& Child : Children)
			{
				FString Name;
				if (Child->AsObject().IsValid() && Child->AsObject()->TryGetStringField(TEXT("Namespace"), Name) && Name == Segment)
				{ Found = Child->AsObject(); break; }
			}
			if (!Found)
			{
				Found = MakeShared<FJsonObject>();
				Found->SetStringField(TEXT("Namespace"), Segment);
				Children.Add(MakeShared<FJsonValueObject>(Found));
				Current->SetArrayField(TEXT("Subnamespaces"), Children);
			}
			Current = Found;
		}
		return Current;
	}

	FString ArchiveText(const TSharedPtr<FJsonObject>& Entry, const TCHAR* Field)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		FString Text;
		if (Entry->TryGetObjectField(Field, Object)) { (*Object)->TryGetStringField(TEXT("Text"), Text); }
		return Text;
	}
}

bool FNKMTextIdentityMigration::Plan(const FString& TargetRoot, const TArray<FNKMTextIdentityRedirect>& Redirects,
	TArray<FNKMLocalizationFileChange>& Changes, FString& Error)
{
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *TargetRoot, TEXT("*.po"), true, false);
	TArray<FString> Archives;
	IFileManager::Get().FindFilesRecursive(Archives, *TargetRoot, TEXT("*.archive"), true, false);
	Files.Append(Archives);
	TArray<FString> Manifests;
	IFileManager::Get().FindFilesRecursive(Manifests, *TargetRoot, TEXT("*.manifest"), true, false);
	Files.Append(Manifests);
	for (const FString& File : Files)
	{
		FNKMLocalizationFileChange Change;
		Change.Path = File;
		if (!FFileHelper::LoadFileToString(Change.Original, *File)) { Error = TEXT("Cannot read translation file: ") + File; return false; }
		Change.Updated = Change.Original;
		if (FPaths::GetExtension(File) == TEXT("po"))
		{
			FPortableObjectFormatDOM DOM;
			FText ParseError;
			if (!DOM.FromString(Change.Original, &ParseError)) { Error = ParseError.ToString(); return false; }
			TMap<FString, TSharedPtr<FPortableObjectEntry>> Entries;
			for (auto It = DOM.GetEntriesIterator(); It; ++It)
			{
				FString NS, Key, Source, Translation;
				PortableObjectPipeline::ParseBasicPOFileEntry(*It.Value(), NS, Key, Source, Translation,
					ELocalizedTextCollapseMode::IdenticalTextIdAndSource, EPortableObjectFormat::Unreal);
				Entries.Add(NS + TEXT(",") + Key, It.Value());
			}
			for (const auto& Redirect : Redirects)
			{
				const FString From = Redirect.FromNamespace + TEXT(",") + Redirect.FromKey;
				const FString To = Redirect.ToNamespace + TEXT(",") + Redirect.ToKey;
				const auto* Entry = Entries.Find(From);
				if (!Entry || PortableObjectPipeline::ConditionPOStringForArchive((*Entry)->MsgId) != Redirect.Source || From == To) { continue; }
				if (const auto* Existing = Entries.Find(To))
				{
					if ((*Existing)->MsgId != (*Entry)->MsgId || (*Existing)->MsgStr != (*Entry)->MsgStr)
					{ Error = TEXT("Conflicting PO destination: ") + To + TEXT(" in ") + File; return false; }
					continue;
				}
				// Copy raw entry blocks so fuzzy flags, plural forms and translator comments survive.
				FString Normalized = Change.Original.Replace(TEXT("\r\n"), TEXT("\n"));
				TArray<FString> Blocks;
				Normalized.ParseIntoArray(Blocks, TEXT("\n\n"), true);
				const FString Context = TEXT("msgctxt \"") + (*Entry)->MsgCtxt + TEXT("\"");
				const FString NewContext = TEXT("msgctxt \"") + PortableObjectPipeline::ConditionIdentityForPO(
					Redirect.ToNamespace, Redirect.ToKey, nullptr, ELocalizedTextCollapseMode::IdenticalTextIdAndSource) + TEXT("\"");
				for (FString Block : Blocks)
				{
					TArray<FString> Lines;
					Block.ParseIntoArrayLines(Lines);
					if (!Lines.Contains(Context)) { continue; }
					Block.ReplaceInline(*Context, *NewContext, ESearchCase::CaseSensitive);
					Change.Updated += TEXT("\n\n") + Block + TEXT("\n");
					Entries.Add(To, *Entry);
					break;
				}
				if (!Entries.Contains(To))
				{ Error = TEXT("Unsupported multiline PO context; no files changed. Re-export this PO before migration: ") + File; return false; }
			}
		}
		else
		{
			TSharedPtr<FJsonObject> Root;
			if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Change.Original), Root) || !Root.IsValid())
			{ Error = TEXT("Invalid archive: ") + File; return false; }
			TMap<FString, TSharedPtr<FJsonObject>> Entries;
			const bool bManifest = FPaths::GetExtension(File) == TEXT("manifest");
			GatherArchiveEntries(Root, FString(), Entries, bManifest);
			bool bChanged = false;
			for (const auto& Redirect : Redirects)
			{
				const FString From = Redirect.FromNamespace + TEXT(",") + Redirect.FromKey;
				const FString To = Redirect.ToNamespace + TEXT(",") + Redirect.ToKey;
				const auto* Entry = Entries.Find(From);
				if (!Entry || ArchiveText(*Entry, TEXT("Source")) != Redirect.Source || From == To) { continue; }
				if (const auto* Existing = Entries.Find(To))
				{
					if (ArchiveText(*Existing, TEXT("Source")) != Redirect.Source
						|| (!bManifest && ArchiveText(*Existing, TEXT("Translation")) != ArchiveText(*Entry, TEXT("Translation"))))
					{ Error = TEXT("Conflicting archive destination: ") + To; return false; }
					continue;
				}
				auto Copy = MakeShared<FJsonObject>(**Entry);
				if (bManifest)
				{
					// Import runs before Gather. Register the copied identity now so archive trimming
					// cannot discard its translation; the next Gather refreshes its source locations.
					const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
					TArray<TSharedPtr<FJsonValue>> NewKeys;
					if ((*Entry)->TryGetArrayField(TEXT("Keys"), Keys))
					{
						for (const auto& Context : *Keys)
						{
							FString Key;
							if (Context->AsObject().IsValid() && Context->AsObject()->TryGetStringField(TEXT("Key"), Key) && Key == Redirect.FromKey)
							{
								auto NewContext = MakeShared<FJsonObject>(*Context->AsObject());
								NewContext->SetStringField(TEXT("Key"), Redirect.ToKey);
								NewKeys.Add(MakeShared<FJsonValueObject>(NewContext));
							}
						}
					}
					Copy->SetArrayField(TEXT("Keys"), NewKeys);
				}
				else { Copy->SetStringField(TEXT("Key"), Redirect.ToKey); }
				auto Destination = FindArchiveNamespace(Root, Redirect.ToNamespace);
				const TArray<TSharedPtr<FJsonValue>>* ExistingChildren = nullptr;
				TArray<TSharedPtr<FJsonValue>> Children;
				if (Destination->TryGetArrayField(TEXT("Children"), ExistingChildren)) { Children = *ExistingChildren; }
				Children.Add(MakeShared<FJsonValueObject>(Copy));
				Destination->SetArrayField(TEXT("Children"), Children);
				Entries.Add(To, Copy);
				bChanged = true;
			}
			if (bChanged)
			{
				Change.Updated.Reset();
				FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Change.Updated));
			}
		}
		if (Change.Original != Change.Updated) { Changes.Add(MoveTemp(Change)); }
	}
	return true;
}

bool FNKMTextIdentityMigration::Apply(const TArray<FNKMLocalizationFileChange>& Changes, FString& BackupRoot, FString& Error)
{
	FNKMLocalizationPublishTransaction Publication;
	if (!Publication.Begin(Error)) { return false; }
	BackupRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("NKMLocalization/Migrations")
		/ FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TSet<FString> Paths;
	TArray<bool> Existed;
	for (int32 Index = 0; Index < Changes.Num(); ++Index)
	{
		const auto& Change = Changes[Index];
		FString Current;
		const bool bExists = IFileManager::Get().FileExists(*Change.Path);
		if (Paths.Contains(Change.Path) || !FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(Change.Path), FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()))
			|| (Change.bMustBeMissing && bExists)
			|| (bExists && (!FFileHelper::LoadFileToString(Current, *Change.Path) || Current != Change.Original
				|| IFileManager::Get().IsReadOnly(*Change.Path))) || (!bExists && !Change.Original.IsEmpty()))
		{ Error = TEXT("Migration refused: duplicate, outside-project, changed, missing or read-only file: ") + Change.Path; return false; }
		Paths.Add(Change.Path);
		Existed.Add(bExists);
	}
	if (!IFileManager::Get().MakeDirectory(*BackupRoot, true)) { Error = TEXT("Cannot create migration backup directory."); return false; }
	FString Inventory;
	for (int32 Index = 0; Index < Changes.Num(); ++Index)
	{
		Inventory += FString::Printf(TEXT("%d [%s]: %s\n"), Index, Existed[Index] ? TEXT("existing") : TEXT("new"), *Changes[Index].Path);
		if (Existed[Index] ? IFileManager::Get().Copy(*(BackupRoot / FString::FromInt(Index)), *Changes[Index].Path, false, false) != COPY_OK
			: !FFileHelper::SaveStringToFile(FString(), *(BackupRoot / FString::FromInt(Index))))
		{ Error = TEXT("Cannot back up migration files; nothing was changed."); return false; }
	}
	if (!FFileHelper::SaveStringToFile(Inventory, *(BackupRoot / TEXT("Files.txt")))) { Error = TEXT("Cannot save backup inventory."); return false; }
	for (const auto& Change : Changes) { if (!Publication.CaptureFile(Change.Path, Error, true)) { return false; } }
	for (int32 Index = 0; Index < Changes.Num(); ++Index)
	{
		const auto& Change = Changes[Index];
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Change.Path), true);
		const FString Temporary = Change.Path + TEXT(".migration-") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const bool bWritten = Change.bDelete ? (!Existed[Index] || IFileManager::Get().Delete(*Change.Path, false, false))
			: FFileHelper::SaveStringToFile(Change.Updated, *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
				&& IFileManager::Get().Move(*Change.Path, *Temporary, true, false);
		if (!bWritten)
		{
			IFileManager::Get().Delete(*Temporary, false, false);
			for (int32 Rollback = 0; Rollback <= Index; ++Rollback)
			{
				if (Existed[Rollback])
				{ IFileManager::Get().Copy(*Changes[Rollback].Path, *(BackupRoot / FString::FromInt(Rollback)), true, false); }
				else { IFileManager::Get().Delete(*Changes[Rollback].Path, false, false); }
			}
			Error = TEXT("Migration write failed; originals were restored where possible. Backups: ") + BackupRoot;
			return false;
		}
		if (!Publication.RecordFileWrite(Change.Path, Error)) { return false; }
	}
	return Publication.Commit(&Error);
}
