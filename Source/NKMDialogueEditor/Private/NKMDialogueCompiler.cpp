#include "NKMDialogueCompiler.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Dialogue/NKMDialogueGameplayTags.h"
#include "Dialogue/NKMDialogueScriptDataAsset.h"
#include "Dialogue/NKMDialogueSettings.h"
#include "Dialogue/NKMDialogueSpeakerDataAsset.h"
#include "Dom/JsonObject.h"
#include "GameplayTagsManager.h"
#include "HAL/FileManager.h"
#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "ISourceControlState.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "SourceControlOperations.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"

namespace NKMDialogueCompilerPrivate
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
		OutError = FString::Printf(TEXT("'%s' is read-only. Check it out in source control before compiling."), *Path);
		return false;
	}

	bool ReadRequiredString(
		const TSharedPtr<FJsonObject>& Object,
		const TCHAR* Field,
		FString& OutValue,
		FString& OutError)
	{
		if (!Object.IsValid() || !Object->TryGetStringField(Field, OutValue) || OutValue.IsEmpty())
		{
			OutError = FString::Printf(TEXT("Missing or empty string field '%s'."), Field);
			return false;
		}
		return true;
	}

	bool ParseFormatArgumentType(
		const FString& Value,
		ENKMTextFormatArgumentType& OutType)
	{
		if (Value == TEXT("FText") || Value == TEXT("Text"))
		{
			OutType = ENKMTextFormatArgumentType::Text;
			return true;
		}
		if (Value == TEXT("int64") || Value == TEXT("Integer"))
		{
			OutType = ENKMTextFormatArgumentType::Integer;
			return true;
		}
		if (Value == TEXT("double") || Value == TEXT("Number"))
		{
			OutType = ENKMTextFormatArgumentType::Number;
			return true;
		}
		if (Value == TEXT("ENKMTextGender") || Value == TEXT("Gender"))
		{
			OutType = ENKMTextFormatArgumentType::Gender;
			return true;
		}
		return false;
	}

	bool ParseFormatBindings(
		const TSharedPtr<FJsonObject>& TextObject,
		const FString& SourceText,
		const bool bRequireCompleteBindings,
		TArray<FNKMDialogueFormatBinding>& OutBindings,
		FString& OutError)
	{
		const FTextFormat Format = FTextFormat::FromString(SourceText);
		if (!Format.IsValid())
		{
			OutError = TEXT("Dialogue source contains an invalid FText format pattern.");
			return false;
		}

		TArray<FString> FormatArgumentNames;
		Format.GetFormatArgumentNames(FormatArgumentNames);
		TSet<FName> RequiredNames;
		for (const FString& ArgumentName : FormatArgumentNames)
		{
			RequiredNames.Add(FName(*ArgumentName));
		}

		const TArray<TSharedPtr<FJsonValue>>* JsonBindings = nullptr;
		if (!TextObject->TryGetArrayField(TEXT("arguments"), JsonBindings))
		{
			if (TextObject->HasField(TEXT("arguments")))
			{
				OutError = TEXT("Text arguments must be an array.");
				return false;
			}
			if (bRequireCompleteBindings && !RequiredNames.IsEmpty())
			{
				OutError = TEXT("Formatted text requires an arguments array.");
				return false;
			}
			return true;
		}

		TSet<FName> BoundNames;
		for (int32 BindingIndex = 0; BindingIndex < JsonBindings->Num(); ++BindingIndex)
		{
			const TSharedPtr<FJsonObject> BindingObject = (*JsonBindings)[BindingIndex].IsValid()
				? (*JsonBindings)[BindingIndex]->AsObject()
				: nullptr;
			FString Name;
			FString Type;
			FString Provider;
			FString Key;
			if (!ReadRequiredString(BindingObject, TEXT("name"), Name, OutError)
				|| !ReadRequiredString(BindingObject, TEXT("type"), Type, OutError)
				|| !ReadRequiredString(BindingObject, TEXT("provider"), Provider, OutError)
				|| !ReadRequiredString(BindingObject, TEXT("key"), Key, OutError))
			{
				OutError = FString::Printf(TEXT("Format argument %d: %s"), BindingIndex, *OutError);
				return false;
			}

			FNKMDialogueFormatBinding& Binding = OutBindings.AddDefaulted_GetRef();
			Binding.ArgumentName = FName(*Name);
			Binding.ProviderId = FName(*Provider);
			Binding.ValueKey = FName(*Key);
			if (!ParseFormatArgumentType(Type, Binding.ArgumentType))
			{
				OutError = FString::Printf(TEXT("Format argument '%s' has unsupported type '%s'."), *Name, *Type);
				return false;
			}

			const UNKMDialogueSettings* DialogueSettings = GetDefault<UNKMDialogueSettings>();
			if (!DialogueSettings->Providers.IsEmpty())
			{
				TArray<FNKMDialogueProvidedValueDescriptor> Descriptors;
				FText ProviderError;
				if (!DialogueSettings->GetProviderValueDescriptors(
					Binding.ProviderId, Descriptors, ProviderError))
				{
					OutError = FString::Printf(
						TEXT("Format argument '%s': %s"), *Name, *ProviderError.ToString());
					return false;
				}
				const bool bCompatibleValue = Descriptors.ContainsByPredicate(
					[&Binding](const FNKMDialogueProvidedValueDescriptor& Descriptor)
					{
						return Descriptor.ValueKey == Binding.ValueKey
							&& Descriptor.ValueType == Binding.ArgumentType;
					});
				if (!bCompatibleValue)
				{
					OutError = FString::Printf(
						TEXT("Format argument '%s': provider '%s' does not expose key '%s' as the selected C++ type."),
						*Name, *Provider, *Key);
					return false;
				}
			}
			if (BoundNames.Contains(Binding.ArgumentName))
			{
				OutError = FString::Printf(TEXT("Format argument '%s' is bound more than once."), *Name);
				return false;
			}
			BoundNames.Add(Binding.ArgumentName);
		}

		bool bArgumentsMatch = BoundNames.Num() == RequiredNames.Num();
		for (const FName RequiredName : RequiredNames)
		{
			bArgumentsMatch &= BoundNames.Contains(RequiredName);
		}
		if (!bArgumentsMatch)
		{
			OutError = TEXT("Text format arguments do not match the source pattern.");
			return false;
		}
		return true;
	}

	bool ParseGameplayTag(const FString& Value, FGameplayTag& OutTag, FString& OutError)
	{
		OutTag = UGameplayTagsManager::Get().RequestGameplayTag(FName(*Value), false);
		if (!OutTag.IsValid())
		{
			OutError = FString::Printf(TEXT("GameplayTag '%s' is not registered."), *Value);
			return false;
		}
		return true;
	}

	bool ParseGameplayTagArray(
		const TSharedPtr<FJsonObject>& Object,
		const TCHAR* Field,
		FGameplayTagContainer& OutTags,
		FString& OutError)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Object.IsValid() || !Object->TryGetArrayField(Field, Values))
		{
			if (Object.IsValid() && Object->HasField(Field))
			{
				OutError = FString::Printf(TEXT("Condition query field '%s' must be an array."), Field);
				return false;
			}
			return true;
		}

		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			FString TagString;
			if (!Value.IsValid() || !Value->TryGetString(TagString) || TagString.IsEmpty())
			{
				OutError = FString::Printf(TEXT("Condition query field '%s' must contain only tag strings."), Field);
				return false;
			}
			FGameplayTag Tag;
			if (!ParseGameplayTag(TagString, Tag, OutError))
			{
				return false;
			}
			OutTags.AddTag(Tag);
		}
		return true;
	}

	bool ParseCondition(
		const TSharedPtr<FJsonObject>& Object,
		FNKMDialogueCondition& OutCondition,
		FString& OutError)
	{
		FString Source;
		FString Type;
		if (!ReadRequiredString(Object, TEXT("source"), Source, OutError)
			|| !ReadRequiredString(Object, TEXT("type"), Type, OutError))
		{
			return false;
		}
		if (Source != TEXT("TargetPlayerASC"))
		{
			OutError = FString::Printf(TEXT("Unsupported Dialogue condition source '%s'."), *Source);
			return false;
		}

		OutCondition = FNKMDialogueCondition();
		OutCondition.Source = ENKMDialogueConditionSource::TargetPlayerASC;
		Object->TryGetBoolField(TEXT("negate"), OutCondition.bNegate);
		if (Type == TEXT("GameplayTag"))
		{
			FString TagString;
			if (!ReadRequiredString(Object, TEXT("tag"), TagString, OutError)
				|| !ParseGameplayTag(TagString, OutCondition.ValueTag, OutError))
			{
				return false;
			}
			OutCondition.TypeTag = NKMDialogueTags::Condition_GameplayTag;
			return true;
		}
		if (Type == TEXT("GameplayTagQuery"))
		{
			const TSharedPtr<FJsonObject>* Query = nullptr;
			if (!Object->TryGetObjectField(TEXT("query"), Query)
				|| !ParseGameplayTagArray(*Query, TEXT("all"), OutCondition.AllTags, OutError)
				|| !ParseGameplayTagArray(*Query, TEXT("any"), OutCondition.AnyTags, OutError)
				|| !ParseGameplayTagArray(*Query, TEXT("none"), OutCondition.NoneTags, OutError))
			{
				if (OutError.IsEmpty())
				{
					OutError = TEXT("GameplayTagQuery requires a query object.");
				}
				return false;
			}
			if (OutCondition.AllTags.IsEmpty()
				&& OutCondition.AnyTags.IsEmpty()
				&& OutCondition.NoneTags.IsEmpty())
			{
				OutError = TEXT("GameplayTagQuery requires at least one tag in all, any, or none.");
				return false;
			}
			OutCondition.TypeTag = NKMDialogueTags::Condition_GameplayTagQuery;
			return true;
		}

		OutError = FString::Printf(TEXT("Unsupported Branch condition type '%s'."), *Type);
		return false;
	}

	bool ValidateSchemaTag(
		const FNKMDialogueProjectSchema& Schema,
		const FName FieldId,
		const FString& Value,
		FString& OutError)
	{
		const FString* Root = Schema.GameplayTagRoots.Find(FieldId);
		if (!Root || Value == *Root || Value.StartsWith(*Root + TEXT("."), ESearchCase::CaseSensitive))
		{
			return true;
		}
		OutError = FString::Printf(
			TEXT("Field '%s' requires a GameplayTag beneath '%s', got '%s'."),
			*FieldId.ToString(), **Root, *Value);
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

	bool IsInsideProject(const FString& Path)
	{
		FString ProjectDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
		FPaths::NormalizeDirectoryName(ProjectDirectory);
		return FPaths::IsUnderDirectory(Path, ProjectDirectory) || Path == ProjectDirectory;
	}

	void ApplyCompiledAsset(
		const UNKMDialogueScriptDataAsset& Source,
		UNKMDialogueScriptDataAsset& Destination)
	{
		Destination.SchemaVersion = Source.SchemaVersion;
		Destination.DialogueId = Source.DialogueId;
		Destination.LocalizationTableId = Source.LocalizationTableId;
		Destination.Presentation = Source.Presentation;
		Destination.EntryNodeId = Source.EntryNodeId;
		Destination.Nodes = Source.Nodes;
		Destination.SpeakerAssets = Source.SpeakerAssets;
	}

	bool ResolveSpeakers(
		const FNKMDialogueRule& Rule,
		const TArray<FName>& SpeakerIds,
		UNKMDialogueScriptDataAsset& Asset,
		FString& OutError)
	{
		FAssetRegistryModule& AssetRegistryModule =
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		TArray<FAssetData> SpeakerAssetData;
		AssetRegistryModule.Get().GetAssetsByClass(
			UNKMDialogueSpeakerDataAsset::StaticClass()->GetClassPathName(),
			SpeakerAssetData,
			true);

		TMap<FName, UNKMDialogueSpeakerDataAsset*> SpeakersById;
		for (const FAssetData& AssetData : SpeakerAssetData)
		{
			UNKMDialogueSpeakerDataAsset* Speaker = Cast<UNKMDialogueSpeakerDataAsset>(AssetData.GetAsset());
			if (!Speaker || Speaker->SpeakerId.IsNone())
			{
				continue;
			}
			if (SpeakersById.Contains(Speaker->SpeakerId))
			{
				OutError = FString::Printf(
					TEXT("Multiple speaker assets define SpeakerId '%s'."),
					*Speaker->SpeakerId.ToString());
				return false;
			}
			SpeakersById.Add(Speaker->SpeakerId, Speaker);
		}

		for (const FName SpeakerId : SpeakerIds)
		{
			UNKMDialogueSpeakerDataAsset** Speaker = SpeakersById.Find(SpeakerId);
			if (!Speaker && Rule.bCreateMissingSpeakerAssets)
			{
				FString SpeakerSuffix = SpeakerId.ToString();
				SpeakerSuffix.RemoveFromStart(TEXT("Speaker."), ESearchCase::CaseSensitive);
				SpeakerSuffix.ReplaceInline(TEXT("."), TEXT(""), ESearchCase::CaseSensitive);
				const FString AssetName = Rule.SpeakerAssetNamePrefix + SpeakerSuffix;
				FString PackageName = Rule.SpeakerAssetRoot;
				PackageName.RemoveFromEnd(TEXT("/"));
				PackageName /= AssetName;
				FText PackageError;
				if (!FPackageName::IsValidLongPackageName(PackageName, true, &PackageError))
				{
					OutError = FString::Printf(
						TEXT("Generated speaker package path is invalid: %s"), *PackageError.ToString());
					return false;
				}

				UPackage* Package = CreatePackage(*PackageName);
				UNKMDialogueSpeakerDataAsset* CreatedSpeaker =
					NewObject<UNKMDialogueSpeakerDataAsset>(
						Package, *AssetName, RF_Public | RF_Standalone);
				CreatedSpeaker->SpeakerId = SpeakerId;
				CreatedSpeaker->DisplayNameText = FNKMTextRef(
					Rule.LocalizationDomain,
					SpeakerId.ToString() + TEXT(".DisplayName"));
				CreatedSpeaker->DefaultEmotionTag = UGameplayTagsManager::Get().RequestGameplayTag(
					TEXT("NKM.Dialogue.Emotion.Neutral"), false);
				Package->MarkPackageDirty();

				const FString PackageFilename = FPackageName::LongPackageNameToFilename(
					PackageName, FPackageName::GetAssetPackageExtension());
				if (!PrepareFileForWrite(PackageFilename, OutError))
				{
					return false;
				}
				FSavePackageArgs SaveArgs;
				SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
				SaveArgs.SaveFlags = SAVE_NoError;
				if (!UPackage::SavePackage(Package, CreatedSpeaker, *PackageFilename, SaveArgs))
				{
					OutError = FString::Printf(
						TEXT("Failed to save generated speaker asset '%s'."), *PackageFilename);
					return false;
				}
				FAssetRegistryModule::AssetCreated(CreatedSpeaker);
				SpeakersById.Add(SpeakerId, CreatedSpeaker);
				Speaker = SpeakersById.Find(SpeakerId);
			}
			if (!Speaker)
			{
				OutError = FString::Printf(
					TEXT("No speaker asset defines SpeakerId '%s'."),
					*SpeakerId.ToString());
				return false;
			}
			Asset.SpeakerAssets.AddUnique(*Speaker);
		}
		return true;
	}
}

bool FNKMDialogueCompiler::LoadRuleSet(
	const FString& RuleSetPath,
	FNKMDialogueRuleSet& OutRuleSet,
	FString& OutError)
{
	OutRuleSet = FNKMDialogueRuleSet();
	const FString ResolvedPath = NKMDialogueCompilerPrivate::ResolveProjectPath(RuleSetPath);
	if (!NKMDialogueCompilerPrivate::IsInsideProject(ResolvedPath))
	{
		OutError = TEXT("Dialogue RuleSet must remain inside the project directory.");
		return false;
	}

	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *ResolvedPath))
	{
		OutError = FString::Printf(TEXT("Failed to read RuleSet '%s'."), *ResolvedPath);
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = FString::Printf(TEXT("RuleSet '%s' is not valid JSON."), *ResolvedPath);
		return false;
	}

	double Version = 0.0;
	const TArray<TSharedPtr<FJsonValue>>* JsonRules = nullptr;
	if (!Root->TryGetNumberField(TEXT("version"), Version)
		|| !Root->TryGetArrayField(TEXT("rules"), JsonRules)
		|| JsonRules->IsEmpty())
	{
		OutError = TEXT("RuleSet requires a version and at least one rule.");
		return false;
	}
	OutRuleSet.Version = static_cast<int32>(Version);
	if (OutRuleSet.Version != 1)
	{
		OutError = FString::Printf(TEXT("Unsupported RuleSet version %d."), OutRuleSet.Version);
		return false;
	}

	TSet<FName> RuleIds;
	for (const TSharedPtr<FJsonValue>& RuleValue : *JsonRules)
	{
		const TSharedPtr<FJsonObject> RuleObject = RuleValue.IsValid() ? RuleValue->AsObject() : nullptr;
		FString Id;
		FNKMDialogueRule Rule;
		if (!NKMDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("id"), Id, OutError)
			|| !NKMDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("sourceRoot"), Rule.SourceRoot, OutError)
			|| !NKMDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("include"), Rule.IncludePattern, OutError)
			|| !NKMDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("schema"), Rule.SchemaPath, OutError)
			|| !NKMDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("outputAssetRoot"), Rule.OutputAssetRoot, OutError)
			|| !NKMDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("assetNamePrefix"), Rule.AssetNamePrefix, OutError)
			|| !NKMDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("speakerAssetRoot"), Rule.SpeakerAssetRoot, OutError)
			|| !NKMDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("speakerAssetNamePrefix"), Rule.SpeakerAssetNamePrefix, OutError))
		{
			return false;
		}

		FString LocalizationDomain;
		if (!NKMDialogueCompilerPrivate::ReadRequiredString(
			RuleObject, TEXT("localizationDomain"), LocalizationDomain, OutError))
		{
			return false;
		}
		Rule.Id = FName(*Id);
		Rule.LocalizationDomain = FName(*LocalizationDomain);
		RuleObject->TryGetStringField(TEXT("stripSourcePrefix"), Rule.StripSourcePrefix);
		RuleObject->TryGetBoolField(
			TEXT("preserveSourceSubdirectories"), Rule.bPreserveSourceSubdirectories);
		RuleObject->TryGetBoolField(TEXT("createMissingSpeakerAssets"), Rule.bCreateMissingSpeakerAssets);
		if (!NKMDialogueCompilerPrivate::ReadRequiredString(
			RuleObject, TEXT("localizationSource"), Rule.LocalizationSourcePath, OutError))
		{
			return false;
		}
		if (RuleIds.Contains(Rule.Id)
			|| !Rule.OutputAssetRoot.StartsWith(TEXT("/Game/"))
			|| !Rule.SpeakerAssetRoot.StartsWith(TEXT("/Game/")))
		{
			OutError = FString::Printf(TEXT("Rule '%s' has a duplicate id or invalid output root."), *Id);
			return false;
		}
		const FString ResolvedSchema = NKMDialogueCompilerPrivate::ResolveProjectPath(Rule.SchemaPath);
		if (!NKMDialogueCompilerPrivate::IsInsideProject(ResolvedSchema)
			|| !IFileManager::Get().FileExists(*ResolvedSchema))
		{
			OutError = FString::Printf(TEXT("Rule '%s' schema is missing or outside the project."), *Id);
			return false;
		}
		const FString ResolvedLocalizationSource =
			NKMDialogueCompilerPrivate::ResolveProjectPath(Rule.LocalizationSourcePath);
		if (!NKMDialogueCompilerPrivate::IsInsideProject(ResolvedLocalizationSource))
		{
			OutError = FString::Printf(TEXT("Rule '%s' localization source is outside the project."), *Id);
			return false;
		}
		RuleIds.Add(Rule.Id);
		OutRuleSet.Rules.Add(MoveTemp(Rule));
	}
	return true;
}

bool FNKMDialogueCompiler::LoadProjectSchema(
	const FNKMDialogueRule& Rule,
	FNKMDialogueProjectSchema& OutSchema,
	FString& OutError)
{
	OutSchema = FNKMDialogueProjectSchema();
	const FString SchemaPath = NKMDialogueCompilerPrivate::ResolveProjectPath(Rule.SchemaPath);
	if (!NKMDialogueCompilerPrivate::IsInsideProject(SchemaPath))
	{
		OutError = TEXT("Dialogue schema must remain inside the project directory.");
		return false;
	}

	FString SchemaText;
	if (!FFileHelper::LoadFileToString(SchemaText, *SchemaPath))
	{
		OutError = FString::Printf(TEXT("Failed to read dialogue schema '%s'."), *SchemaPath);
		return false;
	}
	OutSchema.SchemaHash = ComputeSourceHash(SchemaText);

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(SchemaText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("Dialogue schema is not valid JSON.");
		return false;
	}

	const TSharedPtr<FJsonObject>* Properties = nullptr;
	const TSharedPtr<FJsonObject>* SchemaVersionProperty = nullptr;
	const TSharedPtr<FJsonObject>* Definitions = nullptr;
	const TSharedPtr<FJsonObject>* LinePresentation = nullptr;
	const TSharedPtr<FJsonObject>* LinePresentationProperties = nullptr;
	const TSharedPtr<FJsonObject>* NodeDefinition = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* NodeVariants = nullptr;
	double SchemaVersion = 0.0;
	if (!Root->TryGetObjectField(TEXT("properties"), Properties)
		|| !(*Properties)->TryGetObjectField(TEXT("schemaVersion"), SchemaVersionProperty)
		|| !(*SchemaVersionProperty)->TryGetNumberField(TEXT("const"), SchemaVersion)
		|| !Root->TryGetObjectField(TEXT("$defs"), Definitions)
		|| !(*Definitions)->TryGetObjectField(TEXT("linePresentation"), LinePresentation)
		|| !(*LinePresentation)->TryGetObjectField(TEXT("properties"), LinePresentationProperties)
		|| !(*Definitions)->TryGetObjectField(TEXT("node"), NodeDefinition)
		|| !(*NodeDefinition)->TryGetArrayField(TEXT("oneOf"), NodeVariants))
	{
		OutError = TEXT("Dialogue schema is missing required NKM compiler definitions.");
		return false;
	}
	OutSchema.SchemaVersion = static_cast<int32>(SchemaVersion);

	for (const TPair<FString, TSharedPtr<FJsonValue>>& FieldPair : (*LinePresentationProperties)->Values)
	{
		const TSharedPtr<FJsonObject> Field = FieldPair.Value.IsValid() ? FieldPair.Value->AsObject() : nullptr;
		if (!Field.IsValid())
		{
			continue;
		}
		FString TagRoot;
		if (Field->TryGetStringField(TEXT("x-nkm-tagRoot"), TagRoot))
		{
			OutSchema.GameplayTagRoots.Add(FName(*FieldPair.Key), MoveTemp(TagRoot));
		}
		const TArray<TSharedPtr<FJsonValue>>* EnumValues = nullptr;
		if (Field->TryGetArrayField(TEXT("enum"), EnumValues))
		{
			TSet<FName>& AllowedValues = OutSchema.EnumValues.Add(FName(*FieldPair.Key));
			for (const TSharedPtr<FJsonValue>& EnumValue : *EnumValues)
			{
				AllowedValues.Add(FName(*EnumValue->AsString()));
			}
		}
	}

	for (const TSharedPtr<FJsonValue>& VariantValue : *NodeVariants)
	{
		const TSharedPtr<FJsonObject> Variant = VariantValue.IsValid() ? VariantValue->AsObject() : nullptr;
		const TSharedPtr<FJsonObject>* VariantProperties = nullptr;
		const TSharedPtr<FJsonObject>* TypeProperty = nullptr;
		FString Type;
		if (Variant.IsValid()
			&& Variant->TryGetObjectField(TEXT("properties"), VariantProperties)
			&& (*VariantProperties)->TryGetObjectField(TEXT("type"), TypeProperty)
			&& (*TypeProperty)->TryGetStringField(TEXT("const"), Type))
		{
			OutSchema.NodeTypes.Add(MoveTemp(Type));
		}
	}
	if (OutSchema.SchemaVersion <= 0 || OutSchema.NodeTypes.IsEmpty())
	{
		OutError = TEXT("Dialogue schema defines no usable schema version or node types.");
		return false;
	}
	return true;
}

bool FNKMDialogueCompiler::DiscoverSources(
	const FNKMDialogueRule& Rule,
	TArray<FString>& OutSourcePaths,
	FString& OutError)
{
	OutSourcePaths.Reset();
	const FString SourceRoot = NKMDialogueCompilerPrivate::ResolveProjectPath(Rule.SourceRoot);
	if (!NKMDialogueCompilerPrivate::IsInsideProject(SourceRoot)
		|| !IFileManager::Get().DirectoryExists(*SourceRoot))
	{
		OutError = FString::Printf(TEXT("Source root is missing or outside the project: '%s'."), *SourceRoot);
		return false;
	}

	TArray<FString> Candidates;
	IFileManager::Get().FindFilesRecursive(Candidates, *SourceRoot, TEXT("*.json"), true, false, false);
	for (FString Candidate : Candidates)
	{
		Candidate = FPaths::ConvertRelativePathToFull(Candidate);
		FPaths::NormalizeFilename(Candidate);
		FString RelativePath = Candidate;
		FPaths::MakePathRelativeTo(RelativePath, *(SourceRoot / TEXT("")));
		FPaths::NormalizeFilename(RelativePath);
		if (RelativePath.MatchesWildcard(Rule.IncludePattern, ESearchCase::IgnoreCase))
		{
			OutSourcePaths.Add(MoveTemp(Candidate));
		}
	}
	OutSourcePaths.Sort();
	return true;
}

bool FNKMDialogueCompiler::BuildOutputAssetPath(
	const FNKMDialogueRule& Rule,
	const FString& SourcePath,
	FString& OutAssetPath,
	FString& OutError)
{
	const FString SourceRoot = NKMDialogueCompilerPrivate::ResolveProjectPath(Rule.SourceRoot);
	const FString ResolvedSource = NKMDialogueCompilerPrivate::ResolveProjectPath(SourcePath);
	if (!FPaths::IsUnderDirectory(ResolvedSource, SourceRoot))
	{
		OutError = FString::Printf(TEXT("Source '%s' is outside rule root '%s'."), *ResolvedSource, *SourceRoot);
		return false;
	}

	FString RelativePath = ResolvedSource;
	FPaths::MakePathRelativeTo(RelativePath, *(SourceRoot / TEXT("")));
	FPaths::NormalizeFilename(RelativePath);
	FString RelativeDirectory = FPaths::GetPath(RelativePath);
	FString BaseName = FPaths::GetBaseFilename(RelativePath);
	if (BaseName.EndsWith(TEXT(".dialogue"), ESearchCase::IgnoreCase))
	{
		BaseName.LeftChopInline(9);
	}
	if (BaseName.IsEmpty())
	{
		OutError = TEXT("Dialogue source filename cannot produce an asset name.");
		return false;
	}
	if (!Rule.StripSourcePrefix.IsEmpty())
	{
		BaseName.RemoveFromStart(Rule.StripSourcePrefix, ESearchCase::CaseSensitive);
	}
	if (BaseName.IsEmpty())
	{
		OutError = TEXT("Dialogue source filename is empty after applying stripSourcePrefix.");
		return false;
	}

	FString OutputRoot = Rule.OutputAssetRoot;
	OutputRoot.RemoveFromEnd(TEXT("/"));
	const FString AssetName = Rule.AssetNamePrefix + BaseName;
	const FString PackagePath = !Rule.bPreserveSourceSubdirectories || RelativeDirectory.IsEmpty()
		? OutputRoot / AssetName
		: OutputRoot / RelativeDirectory / AssetName;
	FText PackageError;
	if (!FPackageName::IsValidLongPackageName(PackagePath, true, &PackageError))
	{
		OutError = FString::Printf(TEXT("Generated package path is invalid: %s"), *PackageError.ToString());
		return false;
	}
	OutAssetPath = PackagePath + TEXT(".") + AssetName;
	return true;
}

FString FNKMDialogueCompiler::ComputeSourceHash(const FString& SourceText)
{
	FTCHARToUTF8 Utf8(*SourceText);
	FSHA1 Hasher;
	Hasher.Update(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
	Hasher.Final();
	FSHAHash Hash;
	Hasher.GetHash(Hash.Hash);
	return Hash.ToString();
}

bool FNKMDialogueCompiler::BuildStarterSource(
	const FString& DialogueId,
	FString& OutSourceText,
	FString& OutError)
{
	OutSourceText.Reset();
	OutError.Reset();
	const FString NormalizedDialogueId = DialogueId.TrimStartAndEnd();
	if (NormalizedDialogueId.IsEmpty())
	{
		OutError = TEXT("DialogueId cannot be empty.");
		return false;
	}

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), UNKMDialogueScriptDataAsset::SupportedSchemaVersion);
	Root->SetStringField(TEXT("dialogueId"), NormalizedDialogueId);
	Root->SetStringField(TEXT("entryNodeId"), TEXT("Node.Entry"));

	const TSharedRef<FJsonObject> Presentation = MakeShared<FJsonObject>();
	Presentation->SetStringField(TEXT("styleTag"), NKMDialogueTags::Presentation_Standard.GetTag().ToString());
	Presentation->SetStringField(
		TEXT("enterCueTag"), NKMDialogueTags::Presentation_Standard_Enter_Default.GetTag().ToString());
	Presentation->SetStringField(
		TEXT("exitCueTag"), NKMDialogueTags::Presentation_Standard_Exit_Default.GetTag().ToString());
	Root->SetObjectField(TEXT("presentation"), Presentation);

	const TSharedRef<FJsonObject> EntryNode = MakeShared<FJsonObject>();
	EntryNode->SetStringField(TEXT("nodeId"), TEXT("Node.Entry"));
	EntryNode->SetStringField(TEXT("type"), TEXT("Entry"));
	EntryNode->SetStringField(TEXT("next"), TEXT("Node.End"));
	const TSharedRef<FJsonObject> EndNode = MakeShared<FJsonObject>();
	EndNode->SetStringField(TEXT("nodeId"), TEXT("Node.End"));
	EndNode->SetStringField(TEXT("type"), TEXT("End"));
	Root->SetArrayField(TEXT("nodes"), {
		MakeShared<FJsonValueObject>(EntryNode),
		MakeShared<FJsonValueObject>(EndNode)});

	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&OutSourceText);
	if (!FJsonSerializer::Serialize(Root, Writer))
	{
		OutSourceText.Reset();
		OutError = TEXT("Failed to serialize the new Dialogue JSON.");
		return false;
	}
	return true;
}

bool FNKMDialogueCompiler::ParseSource(
	const FString& SourceText,
	const FNKMDialogueRule& Rule,
	UNKMDialogueScriptDataAsset& OutAsset,
	TArray<FName>& OutSpeakerIds,
	TArray<FNKMDialogueLocalizationSourceRecord>& OutLocalizationRecords,
	FString& OutError)
{
	FNKMDialogueProjectSchema Schema;
	if (!LoadProjectSchema(Rule, Schema, OutError))
	{
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(SourceText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("Dialogue source is not valid JSON.");
		return false;
	}

	double SchemaVersion = 0.0;
	FString DialogueId;
	FString EntryNodeId;
	const TSharedPtr<FJsonObject>* PresentationObject = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* JsonNodes = nullptr;
	if (!Root->TryGetNumberField(TEXT("schemaVersion"), SchemaVersion)
		|| static_cast<int32>(SchemaVersion) < UNKMDialogueScriptDataAsset::MinimumSupportedSchemaVersion
		|| static_cast<int32>(SchemaVersion) > Schema.SchemaVersion
		|| Schema.SchemaVersion != UNKMDialogueScriptDataAsset::SupportedSchemaVersion
		|| !NKMDialogueCompilerPrivate::ReadRequiredString(Root, TEXT("dialogueId"), DialogueId, OutError)
		|| !NKMDialogueCompilerPrivate::ReadRequiredString(Root, TEXT("entryNodeId"), EntryNodeId, OutError)
		|| !Root->TryGetObjectField(TEXT("presentation"), PresentationObject)
		|| !Root->TryGetArrayField(TEXT("nodes"), JsonNodes))
	{
		if (OutError.IsEmpty())
		{
			OutError = TEXT("Dialogue requires a supported schemaVersion, presentation, and nodes.");
		}
		return false;
	}
	const int32 SourceSchemaVersion = static_cast<int32>(SchemaVersion);

	FString StyleTag;
	FString EnterCueTag;
	FString ExitCueTag;
	if (!NKMDialogueCompilerPrivate::ReadRequiredString(*PresentationObject, TEXT("styleTag"), StyleTag, OutError)
		|| !NKMDialogueCompilerPrivate::ReadRequiredString(*PresentationObject, TEXT("enterCueTag"), EnterCueTag, OutError)
		|| !NKMDialogueCompilerPrivate::ReadRequiredString(*PresentationObject, TEXT("exitCueTag"), ExitCueTag, OutError)
		|| !NKMDialogueCompilerPrivate::ParseGameplayTag(StyleTag, OutAsset.Presentation.StyleTag, OutError)
		|| !NKMDialogueCompilerPrivate::ParseGameplayTag(EnterCueTag, OutAsset.Presentation.EnterCueTag, OutError)
		|| !NKMDialogueCompilerPrivate::ParseGameplayTag(ExitCueTag, OutAsset.Presentation.ExitCueTag, OutError))
	{
		return false;
	}

	OutAsset.SchemaVersion = UNKMDialogueScriptDataAsset::SupportedSchemaVersion;
	OutAsset.DialogueId = FName(*DialogueId);
	OutAsset.LocalizationTableId = Rule.LocalizationDomain;
	OutAsset.EntryNodeId = FName(*EntryNodeId);
	OutAsset.Nodes.Reset();
	OutAsset.SpeakerAssets.Reset();
	OutSpeakerIds.Reset();
	OutLocalizationRecords.Reset();

	for (int32 NodeIndex = 0; NodeIndex < JsonNodes->Num(); ++NodeIndex)
	{
		const TSharedPtr<FJsonObject> NodeObject = (*JsonNodes)[NodeIndex].IsValid()
			? (*JsonNodes)[NodeIndex]->AsObject()
			: nullptr;
		FString NodeId;
		FString Type;
		if (!NKMDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("nodeId"), NodeId, OutError)
			|| !NKMDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("type"), Type, OutError))
		{
			OutError = FString::Printf(TEXT("Node %d: %s"), NodeIndex, *OutError);
			return false;
		}

		FNKMDialogueNodeData& Node = OutAsset.Nodes.AddDefaulted_GetRef();
		Node.NodeId = FName(*NodeId);
		if (!Schema.NodeTypes.Contains(Type))
		{
			OutError = FString::Printf(
				TEXT("Node '%s' type '%s' is not allowed by the project schema."), *NodeId, *Type);
			return false;
		}
		if (Type == TEXT("Entry"))
		{
			Node.Type = ENKMDialogueNodeType::Entry;
			FString Next;
			if (!NKMDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("next"), Next, OutError))
			{
				return false;
			}
			Node.NextNodeId = FName(*Next);
		}
		else if (Type == TEXT("Line"))
		{
			Node.Type = ENKMDialogueNodeType::Line;
			FString SpeakerId;
			FString Next;
			const TSharedPtr<FJsonObject>* TextObject = nullptr;
			const TSharedPtr<FJsonObject>* LinePresentation = nullptr;
			if (!NKMDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("speakerId"), SpeakerId, OutError)
				|| !NKMDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("next"), Next, OutError)
				|| !NodeObject->TryGetObjectField(TEXT("text"), TextObject)
				|| !NodeObject->TryGetObjectField(TEXT("presentation"), LinePresentation))
			{
				if (OutError.IsEmpty())
				{
					OutError = FString::Printf(TEXT("Line '%s' requires text and presentation."), *NodeId);
				}
				return false;
			}

			FString TextId;
			FString Source;
			FString Emotion;
			if (!NKMDialogueCompilerPrivate::ReadRequiredString(*TextObject, TEXT("textId"), TextId, OutError)
				|| !NKMDialogueCompilerPrivate::ReadRequiredString(*TextObject, TEXT("source"), Source, OutError)
				|| !NKMDialogueCompilerPrivate::ReadRequiredString(*LinePresentation, TEXT("emotion"), Emotion, OutError)
				|| !NKMDialogueCompilerPrivate::ValidateSchemaTag(Schema, TEXT("emotion"), Emotion, OutError)
				|| !NKMDialogueCompilerPrivate::ParseGameplayTag(Emotion, Node.EmotionTag, OutError))
			{
				return false;
			}
			if (!NKMDialogueCompilerPrivate::ParseFormatBindings(
					*TextObject,
					Source,
					SourceSchemaVersion >= 5,
					Node.FormatBindings,
					OutError))
			{
				OutError = FString::Printf(TEXT("Line '%s': %s"), *NodeId, *OutError);
				return false;
			}

			Node.SpeakerId = FName(*SpeakerId);
			Node.NextNodeId = FName(*Next);
			Node.TextId = FName(*TextId);
			Node.ContentText = FNKMTextRef(Rule.LocalizationDomain, TextId);
			OutSpeakerIds.AddUnique(Node.SpeakerId);
			FNKMDialogueLocalizationSourceRecord& LocalizationRecord =
				OutLocalizationRecords.AddDefaulted_GetRef();
			LocalizationRecord.Domain = Rule.LocalizationDomain;
			LocalizationRecord.TextId = Node.TextId;
			LocalizationRecord.Source = MoveTemp(Source);
			LocalizationRecord.DialogueId = OutAsset.DialogueId;
			LocalizationRecord.NodeId = Node.NodeId;
			LocalizationRecord.SpeakerId = Node.SpeakerId;

			FString PresentationCue;
			if ((*LinePresentation)->TryGetStringField(TEXT("presentationCue"), PresentationCue)
				&& (!NKMDialogueCompilerPrivate::ValidateSchemaTag(
						Schema, TEXT("presentationCue"), PresentationCue, OutError)
					|| !NKMDialogueCompilerPrivate::ParseGameplayTag(
						PresentationCue, Node.PresentationCueTag, OutError)))
			{
				return false;
			}

			FString EnterMotion;
			if ((*LinePresentation)->TryGetStringField(TEXT("enterMotion"), EnterMotion))
			{
				FNKMDialogueMetadataValue& Metadata = Node.PresentationData.AddDefaulted_GetRef();
				Metadata.FieldId = TEXT("EnterMotion");
				Metadata.Type = ENKMDialogueMetadataValueType::GameplayTag;
				if (!NKMDialogueCompilerPrivate::ValidateSchemaTag(
						Schema, TEXT("enterMotion"), EnterMotion, OutError)
					|| !NKMDialogueCompilerPrivate::ParseGameplayTag(
					EnterMotion, Metadata.GameplayTagValue, OutError))
				{
					return false;
				}
			}

			FString TextFormat;
			if ((*LinePresentation)->TryGetStringField(TEXT("textFormat"), TextFormat))
			{
				const TSet<FName>* AllowedFormats = Schema.EnumValues.Find(TEXT("textFormat"));
				if (!AllowedFormats || !AllowedFormats->Contains(FName(*TextFormat)))
				{
					OutError = FString::Printf(
						TEXT("TextFormat '%s' is not allowed by the project schema."), *TextFormat);
					return false;
				}
				FNKMDialogueMetadataValue& Metadata = Node.PresentationData.AddDefaulted_GetRef();
				Metadata.FieldId = TEXT("TextFormat");
				Metadata.Type = ENKMDialogueMetadataValueType::Name;
				Metadata.NameValue = FName(*TextFormat);
			}

			FString VoiceAsset;
			if (NodeObject->TryGetStringField(TEXT("voiceAsset"), VoiceAsset))
			{
				Node.VoiceAsset = FSoftObjectPath(VoiceAsset);
				if (!Node.VoiceAsset.IsValid())
				{
					OutError = FString::Printf(TEXT("Line '%s' has an invalid voiceAsset path."), *NodeId);
					return false;
				}
			}
			double MinimumDisplaySeconds = 0.0;
			if (NodeObject->TryGetNumberField(TEXT("minimumDisplaySeconds"), MinimumDisplaySeconds))
			{
				if (MinimumDisplaySeconds < 0.0)
				{
					OutError = FString::Printf(TEXT("Line '%s' minimumDisplaySeconds cannot be negative."), *NodeId);
					return false;
				}
				Node.MinimumDisplaySeconds = static_cast<float>(MinimumDisplaySeconds);
			}
		}
		else if (Type == TEXT("Choice"))
		{
			Node.Type = ENKMDialogueNodeType::Choice;
			const TArray<TSharedPtr<FJsonValue>>* JsonChoices = nullptr;
			if (!NodeObject->TryGetArrayField(TEXT("choices"), JsonChoices) || JsonChoices->Num() < 2)
			{
				OutError = FString::Printf(TEXT("Choice '%s' requires at least two options."), *NodeId);
				return false;
			}

			for (int32 ChoiceIndex = 0; ChoiceIndex < JsonChoices->Num(); ++ChoiceIndex)
			{
				const TSharedPtr<FJsonObject> ChoiceObject = (*JsonChoices)[ChoiceIndex].IsValid()
					? (*JsonChoices)[ChoiceIndex]->AsObject()
					: nullptr;
				const TSharedPtr<FJsonObject>* TextObject = nullptr;
				FString ChoiceId;
				FString Target;
				if (!NKMDialogueCompilerPrivate::ReadRequiredString(ChoiceObject, TEXT("choiceId"), ChoiceId, OutError)
					|| !NKMDialogueCompilerPrivate::ReadRequiredString(ChoiceObject, TEXT("target"), Target, OutError)
					|| !ChoiceObject->TryGetObjectField(TEXT("text"), TextObject))
				{
					if (OutError.IsEmpty())
					{
						OutError = TEXT("Choice option requires a text object.");
					}
					OutError = FString::Printf(TEXT("Choice '%s' option %d: %s"), *NodeId, ChoiceIndex, *OutError);
					return false;
				}

				FString TextId;
				FString Source;
				if (!NKMDialogueCompilerPrivate::ReadRequiredString(*TextObject, TEXT("textId"), TextId, OutError)
					|| !NKMDialogueCompilerPrivate::ReadRequiredString(*TextObject, TEXT("source"), Source, OutError))
				{
					return false;
				}

				FNKMDialogueChoice& Choice = Node.Choices.AddDefaulted_GetRef();
				Choice.ChoiceId = FName(*ChoiceId);
				Choice.TextId = FName(*TextId);
				Choice.LabelText = FNKMTextRef(Rule.LocalizationDomain, TextId);
				Choice.TargetNodeId = FName(*Target);
				if (!NKMDialogueCompilerPrivate::ParseFormatBindings(
						*TextObject,
						Source,
						SourceSchemaVersion >= 5,
						Choice.FormatBindings,
						OutError))
				{
					OutError = FString::Printf(
						TEXT("Choice '%s' option '%s': %s"), *NodeId, *ChoiceId, *OutError);
					return false;
				}

				FNKMDialogueLocalizationSourceRecord& LocalizationRecord =
					OutLocalizationRecords.AddDefaulted_GetRef();
				LocalizationRecord.Domain = Rule.LocalizationDomain;
				LocalizationRecord.TextId = Choice.TextId;
				LocalizationRecord.Source = MoveTemp(Source);
				LocalizationRecord.DialogueId = OutAsset.DialogueId;
				LocalizationRecord.NodeId = Node.NodeId;
				LocalizationRecord.ChoiceId = Choice.ChoiceId;
			}
		}
		else if (Type == TEXT("Branch"))
		{
			Node.Type = ENKMDialogueNodeType::Branch;
			const TArray<TSharedPtr<FJsonValue>>* Cases = nullptr;
			FString DefaultTarget;
			if (!NodeObject->TryGetArrayField(TEXT("cases"), Cases)
				|| Cases->IsEmpty()
				|| !NKMDialogueCompilerPrivate::ReadRequiredString(
					NodeObject, TEXT("default"), DefaultTarget, OutError))
			{
				if (OutError.IsEmpty())
				{
					OutError = FString::Printf(TEXT("Branch '%s' requires cases and a default target."), *NodeId);
				}
				return false;
			}
			Node.DefaultNodeId = FName(*DefaultTarget);
			for (int32 CaseIndex = 0; CaseIndex < Cases->Num(); ++CaseIndex)
			{
				const TSharedPtr<FJsonObject> CaseObject = (*Cases)[CaseIndex].IsValid()
					? (*Cases)[CaseIndex]->AsObject()
					: nullptr;
				const TSharedPtr<FJsonObject>* ConditionObject = nullptr;
				FString CaseId;
				FString Target;
				if (!NKMDialogueCompilerPrivate::ReadRequiredString(
						CaseObject, TEXT("caseId"), CaseId, OutError)
					|| !NKMDialogueCompilerPrivate::ReadRequiredString(
						CaseObject, TEXT("target"), Target, OutError)
					|| !CaseObject->TryGetObjectField(TEXT("condition"), ConditionObject))
				{
					if (OutError.IsEmpty())
					{
						OutError = TEXT("Branch case requires a condition object.");
					}
					OutError = FString::Printf(
						TEXT("Branch '%s' case %d: %s"), *NodeId, CaseIndex, *OutError);
					return false;
				}

				FNKMDialogueBranchCase& BranchCase = Node.BranchCases.AddDefaulted_GetRef();
				BranchCase.CaseId = FName(*CaseId);
				BranchCase.TargetNodeId = FName(*Target);
				if (!NKMDialogueCompilerPrivate::ParseCondition(
					*ConditionObject, BranchCase.Condition, OutError))
				{
					OutError = FString::Printf(
						TEXT("Branch '%s' case '%s': %s"), *NodeId, *CaseId, *OutError);
					return false;
				}
			}
		}
		else if (Type == TEXT("Jump"))
		{
			Node.Type = ENKMDialogueNodeType::Jump;
			FString Target;
			if (!NKMDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("target"), Target, OutError))
			{
				return false;
			}
			Node.JumpTargetNodeId = FName(*Target);
		}
		else if (Type == TEXT("Action"))
		{
			Node.Type = ENKMDialogueNodeType::Action;
			FString ActionId;
			FString Next;
			if (!NKMDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("actionId"), ActionId, OutError)
				|| !NKMDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("next"), Next, OutError))
			{
				return false;
			}
			Node.ActionId = FName(*ActionId);
			Node.NextNodeId = FName(*Next);
			const TSharedPtr<FJsonObject>* Parameters = nullptr;
			if (NodeObject->TryGetObjectField(TEXT("parameters"), Parameters))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Parameters)->Values)
				{
					FString Value;
					if (!Pair.Value.IsValid() || !Pair.Value->TryGetString(Value))
					{
						OutError = FString::Printf(TEXT("Action '%s' parameter '%s' must be a string."), *NodeId, *Pair.Key);
						return false;
					}
					FNKMDialogueMetadataValue& Parameter = Node.ActionData.AddDefaulted_GetRef();
					Parameter.FieldId = FName(*Pair.Key);
					Parameter.Type = ENKMDialogueMetadataValueType::Name;
					Parameter.NameValue = FName(*Value);
				}
			}
		}
		else if (Type == TEXT("SubDialogue"))
		{
			Node.Type = ENKMDialogueNodeType::SubDialogue;
			FString AssetPath;
			FString Next;
			if (!NKMDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("asset"), AssetPath, OutError)
				|| !NKMDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("next"), Next, OutError))
			{
				return false;
			}
			Node.SubDialogueAsset = FSoftObjectPath(AssetPath);
			Node.NextNodeId = FName(*Next);
			if (!Node.SubDialogueAsset.IsValid())
			{
				OutError = FString::Printf(TEXT("SubDialogue '%s' has an invalid asset path."), *NodeId);
				return false;
			}
		}
		else if (Type == TEXT("Return"))
		{
			Node.Type = ENKMDialogueNodeType::Return;
		}
		else if (Type == TEXT("End"))
		{
			Node.Type = ENKMDialogueNodeType::End;
		}
		else
		{
			OutError = FString::Printf(TEXT("Node '%s' has unsupported type '%s'."), *NodeId, *Type);
			return false;
		}
	}

	FText ValidationError;
	if (!OutAsset.ValidateDialogue(ValidationError, false, false))
	{
		OutError = ValidationError.ToString();
		return false;
	}
	return true;
}

FNKMDialogueCompileOutput FNKMDialogueCompiler::CompileFile(
	const FNKMDialogueRule& Rule,
	const FString& SourcePath)
{
	FNKMDialogueCompileOutput Output;
	Output.RuleId = Rule.Id;
	Output.SourcePath = NKMDialogueCompilerPrivate::ResolveProjectPath(SourcePath);
	if (!BuildOutputAssetPath(Rule, Output.SourcePath, Output.GeneratedAssetPath, Output.Error))
	{
		return Output;
	}

	FString SourceText;
	if (!FFileHelper::LoadFileToString(SourceText, *Output.SourcePath))
	{
		Output.Error = FString::Printf(TEXT("Failed to read dialogue source '%s'."), *Output.SourcePath);
		return Output;
	}
	Output.SourceHash = ComputeSourceHash(SourceText);
	FNKMDialogueProjectSchema Schema;
	if (!LoadProjectSchema(Rule, Schema, Output.Error))
	{
		return Output;
	}
	Output.SchemaHash = Schema.SchemaHash;

	TStrongObjectPtr<UNKMDialogueScriptDataAsset> ParsedAsset(
		NewObject<UNKMDialogueScriptDataAsset>(GetTransientPackage()));
	TArray<FName> SpeakerIds;
	if (!ParseSource(
			SourceText,
			Rule,
			*ParsedAsset,
			SpeakerIds,
			Output.LocalizationRecords,
			Output.Error))
	{
		return Output;
	}
	Output.DialogueId = ParsedAsset->DialogueId;
	if (!NKMDialogueCompilerPrivate::ResolveSpeakers(Rule, SpeakerIds, *ParsedAsset, Output.Error))
	{
		return Output;
	}

	UNKMDialogueScriptDataAsset* ExistingAsset = LoadObject<UNKMDialogueScriptDataAsset>(
		nullptr, *Output.GeneratedAssetPath);
#if WITH_EDITORONLY_DATA
	if (ExistingAsset
		&& ExistingAsset->GeneratedSourceHash == Output.SourceHash
		&& ExistingAsset->GeneratedSchemaHash == Output.SchemaHash
		&& ExistingAsset->GeneratedCompilerVersion == CompilerVersion
		&& ExistingAsset->GeneratedRuleId == Rule.Id)
	{
		Output.Result = ENKMDialogueCompileResult::UpToDate;
		return Output;
	}
#endif

	FText ValidationError;
	if (!ParsedAsset->ValidateDialogue(ValidationError, false, true))
	{
		Output.Error = ValidationError.ToString();
		return Output;
	}
	const FString PackageName = FPackageName::ObjectPathToPackageName(Output.GeneratedAssetPath);
	const FString AssetName = FPackageName::ObjectPathToObjectName(Output.GeneratedAssetPath);
	UPackage* Package = ExistingAsset ? ExistingAsset->GetPackage() : CreatePackage(*PackageName);
	if (!Package)
	{
		Output.Error = FString::Printf(TEXT("Failed to create package '%s'."), *PackageName);
		return Output;
	}
	Package->FullyLoad();

	bool bCreatedAsset = false;
	UNKMDialogueScriptDataAsset* GeneratedAsset = ExistingAsset;
	if (!GeneratedAsset)
	{
		GeneratedAsset = NewObject<UNKMDialogueScriptDataAsset>(
			Package, *AssetName, RF_Public | RF_Standalone);
		bCreatedAsset = true;
	}
	TStrongObjectPtr<UNKMDialogueScriptDataAsset> BackupAsset(
		ExistingAsset ? DuplicateObject(ExistingAsset, GetTransientPackage()) : nullptr);

	GeneratedAsset->Modify();
	NKMDialogueCompilerPrivate::ApplyCompiledAsset(*ParsedAsset, *GeneratedAsset);
#if WITH_EDITORONLY_DATA
	FString RelativeSourcePath = Output.SourcePath;
	FPaths::MakePathRelativeTo(RelativeSourcePath, *FPaths::ProjectDir());
	FPaths::NormalizeFilename(RelativeSourcePath);
	GeneratedAsset->GeneratedSourcePath = MoveTemp(RelativeSourcePath);
	GeneratedAsset->GeneratedRuleId = Rule.Id;
	GeneratedAsset->GeneratedSourceHash = Output.SourceHash;
	GeneratedAsset->GeneratedSchemaHash = Output.SchemaHash;
	GeneratedAsset->GeneratedAssetPath = Output.GeneratedAssetPath;
	GeneratedAsset->GeneratedCompilerVersion = CompilerVersion;
	GeneratedAsset->LastCompileResult = TEXT("Succeeded");
#endif
	Package->MarkPackageDirty();

	const FString PackageFilename = FPackageName::LongPackageNameToFilename(
		PackageName, FPackageName::GetAssetPackageExtension());
	if (!NKMDialogueCompilerPrivate::PrepareFileForWrite(PackageFilename, Output.Error))
	{
		return Output;
	}
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.SaveFlags = SAVE_NoError;
	if (!UPackage::SavePackage(Package, GeneratedAsset, *PackageFilename, SaveArgs))
	{
		if (BackupAsset.IsValid())
		{
			NKMDialogueCompilerPrivate::ApplyCompiledAsset(*BackupAsset, *GeneratedAsset);
#if WITH_EDITORONLY_DATA
			GeneratedAsset->GeneratedSourcePath = BackupAsset->GeneratedSourcePath;
			GeneratedAsset->GeneratedRuleId = BackupAsset->GeneratedRuleId;
			GeneratedAsset->GeneratedSourceHash = BackupAsset->GeneratedSourceHash;
			GeneratedAsset->GeneratedSchemaHash = BackupAsset->GeneratedSchemaHash;
			GeneratedAsset->GeneratedAssetPath = BackupAsset->GeneratedAssetPath;
			GeneratedAsset->GeneratedCompilerVersion = BackupAsset->GeneratedCompilerVersion;
			GeneratedAsset->LastCompileResult = BackupAsset->LastCompileResult;
#endif
		}
		Output.Error = FString::Printf(TEXT("Failed to save generated asset '%s'."), *PackageFilename);
		return Output;
	}

	if (bCreatedAsset)
	{
		FAssetRegistryModule::AssetCreated(GeneratedAsset);
	}
	Output.Result = ENKMDialogueCompileResult::Succeeded;
	return Output;
}

bool FNKMDialogueCompiler::CompileRuleSet(
	const FNKMDialogueRuleSet& RuleSet,
	TArray<FNKMDialogueCompileOutput>& OutResults,
	FString& OutError)
{
	OutResults.Reset();
	TMap<FString, FString> SourceByGeneratedPath;
	TArray<TPair<const FNKMDialogueRule*, FString>> PendingSources;
	for (const FNKMDialogueRule& Rule : RuleSet.Rules)
	{
		TArray<FString> SourcePaths;
		if (!DiscoverSources(Rule, SourcePaths, OutError))
		{
			return false;
		}
		for (const FString& SourcePath : SourcePaths)
		{
			FString GeneratedPath;
			if (!BuildOutputAssetPath(Rule, SourcePath, GeneratedPath, OutError))
			{
				return false;
			}
			if (const FString* ExistingSource = SourceByGeneratedPath.Find(GeneratedPath))
			{
				OutError = FString::Printf(
					TEXT("Dialogue sources '%s' and '%s' map to the same generated asset '%s'."),
					**ExistingSource,
					*SourcePath,
					*GeneratedPath);
				return false;
			}
			SourceByGeneratedPath.Add(GeneratedPath, SourcePath);
			PendingSources.Emplace(&Rule, SourcePath);
		}
	}

	bool bAllSucceeded = true;
	for (const TPair<const FNKMDialogueRule*, FString>& PendingSource : PendingSources)
	{
		FNKMDialogueCompileOutput& Result = OutResults.Add_GetRef(
			CompileFile(*PendingSource.Key, PendingSource.Value));
		if (Result.Result == ENKMDialogueCompileResult::Failed)
		{
			bAllSucceeded = false;
		}
	}
	if (!bAllSucceeded)
	{
		OutError = TEXT("One or more dialogue sources failed to compile.");
	}
	return bAllSucceeded;
}

bool FNKMDialogueCompiler::CompileSource(
	const FNKMDialogueRuleSet& RuleSet,
	const int32 RuleIndex,
	const FString& SourcePath,
	FNKMDialogueCompileOutput& OutResult,
	FString& OutError)
{
	if (!RuleSet.Rules.IsValidIndex(RuleIndex))
	{
		OutError = TEXT("Dialogue source references an invalid rule index.");
		return false;
	}

	const FString RequestedSource = NKMDialogueCompilerPrivate::ResolveProjectPath(SourcePath);
	TMap<FString, FString> SourceByGeneratedPath;
	bool bRegistered = false;
	for (int32 CurrentRuleIndex = 0; CurrentRuleIndex < RuleSet.Rules.Num(); ++CurrentRuleIndex)
	{
		const FNKMDialogueRule& Rule = RuleSet.Rules[CurrentRuleIndex];
		TArray<FString> Sources;
		if (!DiscoverSources(Rule, Sources, OutError))
		{
			return false;
		}
		for (const FString& DiscoveredSource : Sources)
		{
			const FString ResolvedSource = NKMDialogueCompilerPrivate::ResolveProjectPath(DiscoveredSource);
			FString GeneratedPath;
			if (!BuildOutputAssetPath(Rule, ResolvedSource, GeneratedPath, OutError))
			{
				return false;
			}
			if (const FString* ExistingSource = SourceByGeneratedPath.Find(GeneratedPath))
			{
				OutError = FString::Printf(
					TEXT("Dialogue sources '%s' and '%s' map to the same generated asset '%s'."),
					**ExistingSource, *ResolvedSource, *GeneratedPath);
				return false;
			}
			SourceByGeneratedPath.Add(GeneratedPath, ResolvedSource);
			bRegistered |= CurrentRuleIndex == RuleIndex
				&& ResolvedSource.Equals(RequestedSource, ESearchCase::IgnoreCase);
		}
	}
	if (!bRegistered)
	{
		OutError = FString::Printf(TEXT("Dialogue source is not registered by the selected rule: '%s'."), *RequestedSource);
		return false;
	}

	OutResult = CompileFile(RuleSet.Rules[RuleIndex], RequestedSource);
	if (OutResult.Result == ENKMDialogueCompileResult::Failed)
	{
		OutError = OutResult.Error;
		return false;
	}
	return true;
}

bool FNKMDialogueCompiler::FindStaleGeneratedAssets(
	const FNKMDialogueRuleSet& RuleSet,
	TArray<FString>& OutObjectPaths,
	FString& OutError)
{
	OutObjectPaths.Reset();
	TSet<FString> RegisteredSources;
	TSet<FName> RuleIds;
	for (const FNKMDialogueRule& Rule : RuleSet.Rules)
	{
		RuleIds.Add(Rule.Id);
		TArray<FString> Sources;
		if (!DiscoverSources(Rule, Sources, OutError))
		{
			return false;
		}
		for (const FString& Source : Sources)
		{
			RegisteredSources.Add(NKMDialogueCompilerPrivate::ResolveProjectPath(Source).ToLower());
		}
	}

	TArray<FAssetData> Assets;
	FAssetRegistryModule::GetRegistry().GetAssetsByClass(
		UNKMDialogueScriptDataAsset::StaticClass()->GetClassPathName(), Assets, true);
	for (const FAssetData& AssetData : Assets)
	{
		const UNKMDialogueScriptDataAsset* Asset = Cast<UNKMDialogueScriptDataAsset>(AssetData.GetAsset());
		if (!Asset || Asset->GeneratedSourcePath.IsEmpty() || !RuleIds.Contains(Asset->GeneratedRuleId))
		{
			continue;
		}
		const FString SourcePath = NKMDialogueCompilerPrivate::ResolveProjectPath(Asset->GeneratedSourcePath).ToLower();
		if (!RegisteredSources.Contains(SourcePath) || !FPaths::FileExists(SourcePath))
		{
			OutObjectPaths.Add(AssetData.GetObjectPathString());
		}
	}
	OutObjectPaths.Sort();
	return true;
}
