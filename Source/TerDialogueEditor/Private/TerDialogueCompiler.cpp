#include "TerDialogueCompiler.h"
#include "NKMLocalizationPublishTransaction.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationOneClickPipeline.h"
#include "Internationalization/LocKeyFuncs.h"
#include "TerDialogueProjectPaths.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueActionPayload.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Dialogue/TerDialogueSpeakerDataAsset.h"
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

namespace TerDialogueCompilerPrivate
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
		TArray<FTerDialogueFormatBinding>& OutBindings,
		FString& OutError)
	{
		const FTextFormat Format = FTextFormat::FromString(SourceText);
		if (!Format.IsValid())
		{
			OutError = TEXT("Dialogue source contains an invalid FText format pattern.");
			return false;
		}
		TArray<FString> PatternErrors, PatternWarnings;
		if (!FNKMTextFormatValidator::Validate(SourceText, GetDefault<UNKMLocalizationSettings>()->NativeCulture, {}, PatternErrors, PatternWarnings))
		{ OutError = FString::Join(PatternErrors, TEXT("\n")); return false; }

		TArray<FString> FormatArgumentNames;
		Format.GetFormatArgumentNames(FormatArgumentNames);
		TSet<FString, FLocKeySetFuncs> RequiredNames;
		for (const FString& ArgumentName : FormatArgumentNames)
		{
			RequiredNames.Add(ArgumentName);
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

		TSet<FString, FLocKeySetFuncs> BoundNames;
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

			FTerDialogueFormatBinding& Binding = OutBindings.AddDefaulted_GetRef();
			Binding.ArgumentName = Name;
			Binding.ProviderId = FName(*Provider);
			Binding.ValueKey = FName(*Key);
			if (!ParseFormatArgumentType(Type, Binding.ArgumentType))
			{
				OutError = FString::Printf(TEXT("Format argument '%s' has unsupported type '%s'."), *Name, *Type);
				return false;
			}

			const UTerDialogueSettings* DialogueSettings = GetDefault<UTerDialogueSettings>();
			if (!DialogueSettings->Providers.IsEmpty())
			{
				TArray<FTerDialogueProvidedValueDescriptor> Descriptors;
				FText ProviderError;
				if (!DialogueSettings->GetProviderValueDescriptors(
					Binding.ProviderId, Descriptors, ProviderError))
				{
					OutError = FString::Printf(
						TEXT("Format argument '%s': %s"), *Name, *ProviderError.ToString());
					return false;
				}
				const bool bCompatibleValue = Descriptors.ContainsByPredicate(
					[&Binding](const FTerDialogueProvidedValueDescriptor& Descriptor)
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
		for (const FString& RequiredName : RequiredNames)
		{
			bArgumentsMatch &= BoundNames.Contains(RequiredName);
		}
		if (!bArgumentsMatch)
		{
			OutError = TEXT("Text format arguments do not match the source pattern.");
			return false;
		}
		FNKMTextArgumentTypes Types;
		for (const auto& Binding : OutBindings) { Types.Add(Binding.ArgumentName, Binding.ArgumentType); }
		TArray<FString> Errors, Warnings;
		if (!FNKMTextFormatValidator::Validate(SourceText, GetDefault<UNKMLocalizationSettings>()->NativeCulture, Types, Errors, Warnings))
		{ OutError = FString::Join(Errors, TEXT("\n")); return false; }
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
		FTerDialogueCondition& OutCondition,
		FString& OutError)
	{
		FString Source;
		FString Type;
		if (!ReadRequiredString(Object, TEXT("source"), Source, OutError)
			|| !ReadRequiredString(Object, TEXT("type"), Type, OutError))
		{
			return false;
		}
		if (Source == TEXT("ActionResult") && Type == TEXT("ActionResult"))
		{
			OutCondition = FTerDialogueCondition(); OutCondition.Source = ETerDialogueConditionSource::ActionResult;
			Object->TryGetBoolField(TEXT("negate"), OutCondition.bNegate);
			const TSharedPtr<FJsonObject>* Result = nullptr;
			if (!Object->TryGetObjectField(TEXT("result"), Result)) { OutError = TEXT("ActionResult requires result object."); return false; }
			return TerDialogueActionResults::ImportPredicate(*Result, OutCondition.Result, OutError);
		}
		if (Source != TEXT("TargetPlayerASC") && Source != TEXT("DialogueContextTags"))
		{
			OutError = FString::Printf(TEXT("Unsupported Dialogue condition source '%s'."), *Source);
			return false;
		}

		OutCondition = FTerDialogueCondition();
		OutCondition.Source = Source == TEXT("DialogueContextTags")
			? ETerDialogueConditionSource::DialogueContextTags : ETerDialogueConditionSource::TargetPlayerASC;
		Object->TryGetBoolField(TEXT("negate"), OutCondition.bNegate);
		if (Type == TEXT("GameplayTag"))
		{
			FString TagString;
			if (!ReadRequiredString(Object, TEXT("tag"), TagString, OutError)
				|| !ParseGameplayTag(TagString, OutCondition.ValueTag, OutError))
			{
				return false;
			}
			OutCondition.TypeTag = TerDialogueTags::Condition_GameplayTag;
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
			OutCondition.TypeTag = TerDialogueTags::Condition_GameplayTagQuery;
			return true;
		}

		OutError = FString::Printf(TEXT("Unsupported Branch condition type '%s'."), *Type);
		return false;
	}

	bool ValidateSchemaTag(
		const FTerDialogueProjectSchema& Schema,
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
		return TerDialogueProjectPaths::Resolve(Path);
	}

	bool IsInsideProject(const FString& Path)
	{
		FString ProjectDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
		FPaths::NormalizeDirectoryName(ProjectDirectory);
		return FPaths::IsUnderDirectory(Path, ProjectDirectory) || Path == ProjectDirectory;
	}

	void ApplyCompiledAsset(
		const UTerDialogueScriptDataAsset& Source,
		UTerDialogueScriptDataAsset& Destination)
	{
		Destination.SchemaVersion = Source.SchemaVersion;
		Destination.DialogueId = Source.DialogueId;
		Destination.LocalizationTableId = Source.LocalizationTableId;
		Destination.Presentation = Source.Presentation;
		Destination.ExecutionMode = Source.ExecutionMode;
		Destination.EntryNodeId = Source.EntryNodeId;
		Destination.Nodes = Source.Nodes;
		Destination.SpeakerAssets = Source.SpeakerAssets;
	}

	bool ResolveSpeakers(
		const FTerDialogueRule& Rule,
		const TArray<FName>& SpeakerIds,
		UTerDialogueScriptDataAsset& Asset,
		FString& OutError,
		FNKMLocalizationPublishTransaction& Publication)
	{
		FAssetRegistryModule& AssetRegistryModule =
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		TArray<FAssetData> SpeakerAssetData;
		AssetRegistryModule.Get().GetAssetsByClass(
			UTerDialogueSpeakerDataAsset::StaticClass()->GetClassPathName(),
			SpeakerAssetData,
			true);

		TMap<FName, UTerDialogueSpeakerDataAsset*> SpeakersById;
		for (const FAssetData& AssetData : SpeakerAssetData)
		{
			if (!AssetData.PackagePath.ToString().StartsWith(Rule.SpeakerAssetRoot + TEXT("/"))
				&& AssetData.PackagePath.ToString() != Rule.SpeakerAssetRoot) { continue; }
			UTerDialogueSpeakerDataAsset* Speaker = Cast<UTerDialogueSpeakerDataAsset>(AssetData.GetAsset());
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
			UTerDialogueSpeakerDataAsset** Speaker = SpeakersById.Find(SpeakerId);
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

				if (FPackageName::DoesPackageExist(PackageName))
				{
					OutError = TEXT("Speaker output is already occupied: ") + PackageName;
					return false;
				}
				const FString PackageFilename = FPackageName::LongPackageNameToFilename(
					PackageName, FPackageName::GetAssetPackageExtension());
				if (!PrepareFileForWrite(PackageFilename, OutError)) { return false; }
				UPackage* Package = CreatePackage(*PackageName);
				UTerDialogueSpeakerDataAsset* CreatedSpeaker =
					NewObject<UTerDialogueSpeakerDataAsset>(
						Package, *AssetName, RF_Public | RF_Standalone);
				if (!Publication.CaptureAsset(CreatedSpeaker, true, OutError)) { return false; }
				CreatedSpeaker->SpeakerId = SpeakerId;
				CreatedSpeaker->DisplayNameText = FNKMTextRef(
					Rule.LocalizationDomain,
					SpeakerId.ToString() + TEXT(".DisplayName"));
				CreatedSpeaker->DefaultEmotionTag = UGameplayTagsManager::Get().RequestGameplayTag(
					TEXT("Ter.Dialogue.Emotion.Neutral"), false);
				Package->MarkPackageDirty();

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
				if (!Publication.RecordFileWrite(PackageFilename, OutError)) { return false; }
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

			UTerDialogueSpeakerDataAsset* ResolvedSpeaker = *Speaker;
			if (ResolvedSpeaker->DisplayNameText.TableId != Rule.LocalizationDomain)
			{
				const FString SpeakerFilename = FPackageName::LongPackageNameToFilename(
					ResolvedSpeaker->GetPackage()->GetName(), FPackageName::GetAssetPackageExtension());
				if (!PrepareFileForWrite(SpeakerFilename, OutError)
					|| !Publication.CaptureAsset(ResolvedSpeaker, false, OutError)) { return false; }
				ResolvedSpeaker->Modify();
				ResolvedSpeaker->DisplayNameText.TableId = Rule.LocalizationDomain;
				if (ResolvedSpeaker->DisplayNameText.Key.IsEmpty())
				{
					ResolvedSpeaker->DisplayNameText.Key = SpeakerId.ToString() + TEXT(".DisplayName");
				}
				UPackage* SpeakerPackage = ResolvedSpeaker->GetPackage();
				SpeakerPackage->MarkPackageDirty();
				FSavePackageArgs SaveArgs;
				SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
				SaveArgs.SaveFlags = SAVE_NoError;
				if (!UPackage::SavePackage(SpeakerPackage, ResolvedSpeaker, *SpeakerFilename, SaveArgs))
				{
					OutError = FString::Printf(
						TEXT("Failed to migrate speaker localization table in '%s'."), *SpeakerFilename);
					return false;
				}
				if (!Publication.RecordFileWrite(SpeakerFilename, OutError)) { return false; }
			}

			Asset.SpeakerAssets.AddUnique(ResolvedSpeaker);
		}
		return true;
	}
}

bool FTerDialogueCompiler::LoadRuleSet(
	const FString& RuleSetPath,
	FTerDialogueRuleSet& OutRuleSet,
	FString& OutError)
{
	OutRuleSet = FTerDialogueRuleSet();
	const FString ResolvedPath = TerDialogueCompilerPrivate::ResolveProjectPath(RuleSetPath);
	if (!TerDialogueCompilerPrivate::IsInsideProject(ResolvedPath))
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
		FTerDialogueRule Rule;
		if (!TerDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("id"), Id, OutError)
			|| !TerDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("sourceRoot"), Rule.SourceRoot, OutError)
			|| !TerDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("include"), Rule.IncludePattern, OutError)
			|| !TerDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("schema"), Rule.SchemaPath, OutError)
			|| !TerDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("outputAssetRoot"), Rule.OutputAssetRoot, OutError)
			|| !TerDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("assetNamePrefix"), Rule.AssetNamePrefix, OutError)
			|| !TerDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("speakerAssetRoot"), Rule.SpeakerAssetRoot, OutError)
			|| !TerDialogueCompilerPrivate::ReadRequiredString(RuleObject, TEXT("speakerAssetNamePrefix"), Rule.SpeakerAssetNamePrefix, OutError))
		{
			return false;
		}

		FString LocalizationDomain;
		if (!TerDialogueCompilerPrivate::ReadRequiredString(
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
		if (!TerDialogueCompilerPrivate::ReadRequiredString(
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
		const FString ResolvedSchema = TerDialogueCompilerPrivate::ResolveProjectPath(Rule.SchemaPath);
		if (!TerDialogueCompilerPrivate::IsInsideProject(ResolvedSchema)
			|| !IFileManager::Get().FileExists(*ResolvedSchema))
		{
			OutError = FString::Printf(TEXT("Rule '%s' schema is missing or outside the project."), *Id);
			return false;
		}
		const FString ResolvedLocalizationSource =
			TerDialogueCompilerPrivate::ResolveProjectPath(Rule.LocalizationSourcePath);
		if (!TerDialogueCompilerPrivate::IsInsideProject(ResolvedLocalizationSource))
		{
			OutError = FString::Printf(TEXT("Rule '%s' localization source is outside the project."), *Id);
			return false;
		}
		RuleIds.Add(Rule.Id);
		OutRuleSet.Rules.Add(MoveTemp(Rule));
	}
	return true;
}

bool FTerDialogueCompiler::LoadProjectSchema(
	const FTerDialogueRule& Rule,
	FTerDialogueProjectSchema& OutSchema,
	FString& OutError)
{
	OutSchema = FTerDialogueProjectSchema();
	const FString SchemaPath = TerDialogueCompilerPrivate::ResolveProjectPath(Rule.SchemaPath);
	if (!TerDialogueCompilerPrivate::IsInsideProject(SchemaPath))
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
		else if (TypeProperty && TypeProperty->IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* Types = nullptr;
			if ((*TypeProperty)->TryGetArrayField(TEXT("enum"), Types))
			{ for (const auto& Value : *Types) { if (Value.IsValid() && Value->Type == EJson::String) { OutSchema.NodeTypes.Add(Value->AsString()); } } }
		}
	}
	if (OutSchema.SchemaVersion <= 0 || OutSchema.NodeTypes.IsEmpty())
	{
		OutError = TEXT("Dialogue schema defines no usable schema version or node types.");
		return false;
	}
	return true;
}

bool FTerDialogueCompiler::DiscoverSources(
	const FTerDialogueRule& Rule,
	TArray<FString>& OutSourcePaths,
	FString& OutError)
{
	OutSourcePaths.Reset();
	const FString SourceRoot = TerDialogueCompilerPrivate::ResolveProjectPath(Rule.SourceRoot);
	if (!TerDialogueCompilerPrivate::IsInsideProject(SourceRoot)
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

bool FTerDialogueCompiler::BuildOutputAssetPath(
	const FTerDialogueRule& Rule,
	const FString& SourcePath,
	FString& OutAssetPath,
	FString& OutError)
{
	const FString SourceRoot = TerDialogueCompilerPrivate::ResolveProjectPath(Rule.SourceRoot);
	const FString ResolvedSource = TerDialogueCompilerPrivate::ResolveProjectPath(SourcePath);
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

FString FTerDialogueCompiler::ComputeSourceHash(const FString& SourceText)
{
	FTCHARToUTF8 Utf8(*SourceText);
	FSHA1 Hasher;
	Hasher.Update(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
	Hasher.Final();
	FSHAHash Hash;
	Hasher.GetHash(Hash.Hash);
	return Hash.ToString();
}

bool FTerDialogueCompiler::BuildStarterSource(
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
	Root->SetNumberField(TEXT("schemaVersion"), UTerDialogueScriptDataAsset::SupportedSchemaVersion);
	Root->SetStringField(TEXT("dialogueId"), NormalizedDialogueId);
	Root->SetStringField(TEXT("entryNodeId"), TEXT("Node.Entry"));

	const TSharedRef<FJsonObject> Presentation = MakeShared<FJsonObject>();
	Presentation->SetStringField(TEXT("styleTag"), TerDialogueTags::Presentation_Standard.GetTag().ToString());
	Presentation->SetStringField(
		TEXT("enterCueTag"), TerDialogueTags::Presentation_Standard_Enter_Default.GetTag().ToString());
	Presentation->SetStringField(
		TEXT("exitCueTag"), TerDialogueTags::Presentation_Standard_Exit_Default.GetTag().ToString());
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

bool FTerDialogueCompiler::ParseSource(
	const FString& SourceText,
	const FTerDialogueRule& Rule,
	UTerDialogueScriptDataAsset& OutAsset,
	TArray<FName>& OutSpeakerIds,
	TArray<FTerDialogueLocalizationSourceRecord>& OutLocalizationRecords,
	FString& OutError)
{
	FTerDialogueProjectSchema Schema;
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
		|| !FMath::IsFinite(SchemaVersion) || SchemaVersion < 0 || SchemaVersion > MAX_int32 || FMath::FloorToDouble(SchemaVersion) != SchemaVersion
		|| static_cast<int32>(SchemaVersion) < UTerDialogueScriptDataAsset::MinimumSupportedSchemaVersion
		|| static_cast<int32>(SchemaVersion) > Schema.SchemaVersion
		|| Schema.SchemaVersion != UTerDialogueScriptDataAsset::SupportedSchemaVersion
		|| !TerDialogueCompilerPrivate::ReadRequiredString(Root, TEXT("dialogueId"), DialogueId, OutError)
		|| !TerDialogueCompilerPrivate::ReadRequiredString(Root, TEXT("entryNodeId"), EntryNodeId, OutError)
		|| !Root->TryGetArrayField(TEXT("nodes"), JsonNodes))
	{
		if (OutError.IsEmpty())
		{
			OutError = TEXT("Dialogue requires a supported schemaVersion and nodes.");
		}
		return false;
	}
	const int32 SourceSchemaVersion = static_cast<int32>(SchemaVersion);
	OutAsset.ExecutionMode = ETerDialogueExecutionMode::Dialogue;
	if (Root->HasField(TEXT("executionMode")))
	{
		FString Mode;
		if (SourceSchemaVersion < 7 || !Root->TryGetStringField(TEXT("executionMode"), Mode)
			|| (Mode != TEXT("Dialogue") && Mode != TEXT("CinematicOnly")))
		{ OutError = TEXT("executionMode requires schemaVersion 7 and Dialogue or CinematicOnly."); return false; }
		OutAsset.ExecutionMode = Mode == TEXT("CinematicOnly") ? ETerDialogueExecutionMode::CinematicOnly : ETerDialogueExecutionMode::Dialogue;
	}
	if (!Root->HasField(TEXT("presentation"))) Root->SetObjectField(TEXT("presentation"), MakeShared<FJsonObject>());
	if (!Root->TryGetObjectField(TEXT("presentation"), PresentationObject))
	{
		OutError = TEXT("Dialogue presentation must be an object when provided.");
		return false;
	}
	OutAsset.Presentation = {};
	auto ReadOptionalTag = [&OutError](const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, FGameplayTag& Tag)
	{
		if (!Object->HasField(Field)) return true;
		FString Value;
		if (!Object->TryGetStringField(Field, Value))
		{
			OutError = FString::Printf(TEXT("Presentation '%s' must be a string."), Field);
			return false;
		}
		return Value.IsEmpty() || TerDialogueCompilerPrivate::ParseGameplayTag(Value, Tag, OutError);
	};

	if (!ReadOptionalTag(*PresentationObject, TEXT("styleTag"), OutAsset.Presentation.StyleTag)
		|| !ReadOptionalTag(*PresentationObject, TEXT("enterCueTag"), OutAsset.Presentation.EnterCueTag)
		|| !ReadOptionalTag(*PresentationObject, TEXT("exitCueTag"), OutAsset.Presentation.ExitCueTag))
	{
		return false;
	}

	OutAsset.SchemaVersion = UTerDialogueScriptDataAsset::SupportedSchemaVersion;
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
		if (!TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("nodeId"), NodeId, OutError)
			|| !TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("type"), Type, OutError))
		{
			OutError = FString::Printf(TEXT("Node %d: %s"), NodeIndex, *OutError);
			return false;
		}

		FTerDialogueNodeData& Node = OutAsset.Nodes.AddDefaulted_GetRef();
		Node.NodeId = FName(*NodeId);
		if (NodeObject->HasField(TEXT("continueImmediately")))
		{
			const TSharedPtr<FJsonValue> ImmediateValue = NodeObject->TryGetField(TEXT("continueImmediately"));
			if (SourceSchemaVersion < 11 || Type != TEXT("Line")
				|| !ImmediateValue.IsValid() || ImmediateValue->Type != EJson::Boolean
				|| !ImmediateValue->TryGetBool(Node.bContinueImmediately))
			{
				OutError = TEXT("continueImmediately requires a boolean on a Line in schemaVersion 11.");
				return false;
			}
		}
		if (!Schema.NodeTypes.Contains(Type))
		{
			OutError = FString::Printf(
				TEXT("Node '%s' type '%s' is not allowed by the project schema."), *NodeId, *Type);
			return false;
		}
		if (Type == TEXT("Entry"))
		{
			Node.Type = ETerDialogueNodeType::Entry;
			FString Next;
			if (!TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("next"), Next, OutError))
			{
				return false;
			}
			Node.NextNodeId = FName(*Next);
		}
		else if (Type == TEXT("Line"))
		{
			Node.Type = ETerDialogueNodeType::Line;
			FString SpeakerId;
			FString Next;
			const TSharedPtr<FJsonObject>* TextObject = nullptr;
			const TSharedPtr<FJsonObject>* LinePresentation = nullptr;
			if (!NodeObject->HasField(TEXT("presentation"))) NodeObject->SetObjectField(TEXT("presentation"), MakeShared<FJsonObject>());
			if (!TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("speakerId"), SpeakerId, OutError)
				|| !TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("next"), Next, OutError)
				|| !NodeObject->TryGetObjectField(TEXT("text"), TextObject)
				|| !NodeObject->TryGetObjectField(TEXT("presentation"), LinePresentation))
			{
				if (OutError.IsEmpty())
				{
					OutError = FString::Printf(TEXT("Line '%s' requires text and an object for presentation if supplied."), *NodeId);
				}
				return false;
			}

			FString TextId;
			FString Source;
			if (!TerDialogueCompilerPrivate::ReadRequiredString(*TextObject, TEXT("textId"), TextId, OutError)
				|| !TerDialogueCompilerPrivate::ReadRequiredString(*TextObject, TEXT("source"), Source, OutError)
				|| !ReadOptionalTag(*LinePresentation, TEXT("emotion"), Node.EmotionTag))
			{
				return false;
			}
			if (Node.EmotionTag.IsValid() && !TerDialogueCompilerPrivate::ValidateSchemaTag(
				Schema, TEXT("emotion"), Node.EmotionTag.ToString(), OutError)) return false;
			if (!TerDialogueCompilerPrivate::ParseFormatBindings(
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
			FTerDialogueLocalizationSourceRecord& LocalizationRecord =
				OutLocalizationRecords.AddDefaulted_GetRef();
			LocalizationRecord.Domain = Rule.LocalizationDomain;
			LocalizationRecord.TextId = Node.TextId;
			LocalizationRecord.Source = MoveTemp(Source);
			LocalizationRecord.DialogueId = OutAsset.DialogueId;
			LocalizationRecord.NodeId = Node.NodeId;
			LocalizationRecord.SpeakerId = Node.SpeakerId;
			for (const auto& Binding : Node.FormatBindings) { LocalizationRecord.ArgumentTypes.Add(Binding.ArgumentName, Binding.ArgumentType); }

			FString PresentationCue;
			if ((*LinePresentation)->TryGetStringField(TEXT("presentationCue"), PresentationCue)
				&& (!TerDialogueCompilerPrivate::ValidateSchemaTag(
						Schema, TEXT("presentationCue"), PresentationCue, OutError)
					|| !TerDialogueCompilerPrivate::ParseGameplayTag(
						PresentationCue, Node.PresentationCueTag, OutError)))
			{
				return false;
			}

			FString EnterMotion;
			if ((*LinePresentation)->TryGetStringField(TEXT("enterMotion"), EnterMotion))
			{
				FTerDialogueMetadataValue& Metadata = Node.PresentationData.AddDefaulted_GetRef();
				Metadata.FieldId = TEXT("EnterMotion");
				Metadata.Type = ETerDialogueMetadataValueType::GameplayTag;
				if (!TerDialogueCompilerPrivate::ValidateSchemaTag(
						Schema, TEXT("enterMotion"), EnterMotion, OutError)
					|| !TerDialogueCompilerPrivate::ParseGameplayTag(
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
				FTerDialogueMetadataValue& Metadata = Node.PresentationData.AddDefaulted_GetRef();
				Metadata.FieldId = TEXT("TextFormat");
				Metadata.Type = ETerDialogueMetadataValueType::Name;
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
			FString AdvancePolicy;
			if (NodeObject->TryGetStringField(TEXT("advancePolicy"), AdvancePolicy))
			{
				if (AdvancePolicy != TEXT("Manual") && AdvancePolicy != TEXT("Timed"))
				{
					OutError = TEXT("advancePolicy must be Manual or Timed.");
					return false;
				}
				Node.AdvancePolicy = AdvancePolicy == TEXT("Timed") ? ETerDialogueAdvancePolicy::Timed : ETerDialogueAdvancePolicy::Manual;
			}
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
			Node.Type = ETerDialogueNodeType::Choice;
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
				if (!TerDialogueCompilerPrivate::ReadRequiredString(ChoiceObject, TEXT("choiceId"), ChoiceId, OutError)
					|| !TerDialogueCompilerPrivate::ReadRequiredString(ChoiceObject, TEXT("target"), Target, OutError)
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
				if (!TerDialogueCompilerPrivate::ReadRequiredString(*TextObject, TEXT("textId"), TextId, OutError)
					|| !TerDialogueCompilerPrivate::ReadRequiredString(*TextObject, TEXT("source"), Source, OutError))
				{
					return false;
				}

				FTerDialogueChoice& Choice = Node.Choices.AddDefaulted_GetRef();
				Choice.ChoiceId = FName(*ChoiceId);
				Choice.TextId = FName(*TextId);
				Choice.LabelText = FNKMTextRef(Rule.LocalizationDomain, TextId);
				Choice.TargetNodeId = FName(*Target);
				if (!TerDialogueCompilerPrivate::ParseFormatBindings(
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

				FTerDialogueLocalizationSourceRecord& LocalizationRecord =
					OutLocalizationRecords.AddDefaulted_GetRef();
				LocalizationRecord.Domain = Rule.LocalizationDomain;
				LocalizationRecord.TextId = Choice.TextId;
				LocalizationRecord.Source = MoveTemp(Source);
				LocalizationRecord.DialogueId = OutAsset.DialogueId;
				LocalizationRecord.NodeId = Node.NodeId;
				LocalizationRecord.ChoiceId = Choice.ChoiceId;
				for (const auto& Binding : Choice.FormatBindings) { LocalizationRecord.ArgumentTypes.Add(Binding.ArgumentName, Binding.ArgumentType); }
			}
		}
		else if (Type == TEXT("Branch"))
		{
			Node.Type = ETerDialogueNodeType::Branch;
			const TArray<TSharedPtr<FJsonValue>>* Cases = nullptr;
			FString DefaultTarget;
			if (!NodeObject->TryGetArrayField(TEXT("cases"), Cases)
				|| Cases->IsEmpty()
				|| !TerDialogueCompilerPrivate::ReadRequiredString(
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
				if (!TerDialogueCompilerPrivate::ReadRequiredString(
						CaseObject, TEXT("caseId"), CaseId, OutError)
					|| !TerDialogueCompilerPrivate::ReadRequiredString(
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

				FTerDialogueBranchCase& BranchCase = Node.BranchCases.AddDefaulted_GetRef();
				BranchCase.CaseId = FName(*CaseId);
				BranchCase.TargetNodeId = FName(*Target);
				if (!TerDialogueCompilerPrivate::ParseCondition(
					*ConditionObject, BranchCase.Condition, OutError))
				{
					OutError = FString::Printf(
						TEXT("Branch '%s' case '%s': %s"), *NodeId, *CaseId, *OutError);
					return false;
				}
				if (BranchCase.Condition.Source == ETerDialogueConditionSource::ActionResult && SourceSchemaVersion < 10)
				{ OutError = TEXT("ActionResult requires schemaVersion 10."); return false; }
			}
		}
		else if (Type == TEXT("Jump"))
		{
			Node.Type = ETerDialogueNodeType::Jump;
			FString Target;
			if (!TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("target"), Target, OutError))
			{
				return false;
			}
			Node.JumpTargetNodeId = FName(*Target);
		}
		else if (Type == TEXT("Action"))
		{
			Node.Type = ETerDialogueNodeType::Action;
			if (SourceSchemaVersion < 10 && (NodeObject->HasField(TEXT("resultKey")) || NodeObject->HasField(TEXT("executionFailureTarget"))
				|| NodeObject->HasField(TEXT("allowSkip")) || NodeObject->HasField(TEXT("skipFireAndForget"))))
			{ OutError = TEXT("Action results and skip policy require schemaVersion 10."); return false; }
			FString ActionId;
			FString Next;
			FString ActionTag;
			if (NodeObject->TryGetStringField(TEXT("actionTag"), ActionTag))
			{
				if (!TerDialogueCompilerPrivate::ParseGameplayTag(ActionTag, Node.ActionTag, OutError)) { return false; }
				// Optional label for tag Actions; the editor round-trips it through the source JSON.
				NodeObject->TryGetStringField(TEXT("actionId"), ActionId);
				FString WaitPolicy;
				if (NodeObject->TryGetStringField(TEXT("waitPolicy"), WaitPolicy))
				{
					if (WaitPolicy != TEXT("FireAndForget") && WaitPolicy != TEXT("WaitForCompletion"))
					{
						OutError = TEXT("waitPolicy must be FireAndForget or WaitForCompletion.");
						return false;
					}
					Node.ActionWaitPolicy = WaitPolicy == TEXT("WaitForCompletion")
						? ETerDialogueActionWaitPolicy::WaitForCompletion : ETerDialogueActionWaitPolicy::FireAndForget;
				}
				double Timeout = Node.ActionTimeoutSeconds;
				NodeObject->TryGetNumberField(TEXT("timeoutSeconds"), Timeout);
				Node.ActionTimeoutSeconds = static_cast<float>(Timeout);
			}
			else if (!TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("actionId"), ActionId, OutError))
			{
				return false;
			}
			if (!TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("next"), Next, OutError))
			{
				return false;
			}
			Node.ActionId = FName(*ActionId);
			FString ResultKey, FailureTarget;
			NodeObject->TryGetStringField(TEXT("resultKey"), ResultKey); Node.ResultKey = FName(*ResultKey);
			NodeObject->TryGetStringField(TEXT("executionFailureTarget"), FailureTarget); Node.ExecutionFailureTarget = FName(*FailureTarget);
			NodeObject->TryGetBoolField(TEXT("allowSkip"), Node.bAllowActionSkip);
			NodeObject->TryGetBoolField(TEXT("skipFireAndForget"), Node.bSkipFireAndForget);
			Node.NextNodeId = FName(*Next);
			const TSharedPtr<FJsonObject>* Parameters = nullptr;
			if (NodeObject->HasField(TEXT("payload")) || NodeObject->HasField(TEXT("payloadVersion")))
			{
				if (SourceSchemaVersion < 6) { OutError = TEXT("Typed Action payload requires schemaVersion 6."); return false; }
				const TSharedPtr<FJsonObject>* Payload = nullptr;
				double Version = 0;
				FText PayloadError;
				if (!NodeObject->TryGetObjectField(TEXT("payload"), Payload)
					|| !NodeObject->TryGetNumberField(TEXT("payloadVersion"), Version)
					|| !FMath::IsFinite(Version) || Version < 1 || Version > MAX_int32 || FMath::FloorToDouble(Version) != Version)
				{ OutError = TEXT("Typed Action requires payload object and a positive integer payloadVersion."); return false; }
				Node.ActionPayloadVersion = static_cast<int32>(Version);
				if (!TerDialogueActionPayload::Import(Node.ActionTag, Node.ActionPayloadVersion, *Payload, Node.ActionPayload, PayloadError))
				{ OutError = PayloadError.ToString(); return false; }
			}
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
					FTerDialogueMetadataValue& Parameter = Node.ActionData.AddDefaulted_GetRef();
					Parameter.FieldId = FName(*Pair.Key);
					Parameter.Type = ETerDialogueMetadataValueType::Name;
					Parameter.NameValue = FName(*Value);
				}
			}
		}
		else if (Type == TEXT("SubDialogue"))
		{
			Node.Type = ETerDialogueNodeType::SubDialogue;
			FString AssetPath;
			FString Next;
			if (!TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("asset"), AssetPath, OutError)
				|| !TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("next"), Next, OutError))
			{
				return false;
			}
			Node.SubDialogueAsset = FSoftObjectPath(AssetPath);
			const TSharedPtr<FJsonObject>* Exports = nullptr;
			if (NodeObject->TryGetObjectField(TEXT("resultExports"), Exports))
			{
				if (SourceSchemaVersion < 10) { OutError = TEXT("Result exports require schemaVersion 10."); return false; }
				for (const auto& Pair : (*Exports)->Values)
				{ FString Target; if (!Pair.Value->TryGetString(Target) || Pair.Key.IsEmpty() || Target.IsEmpty()) { OutError = TEXT("Result exports require source/target keys."); return false; } Node.SubDialogueResultExports.Add(FName(*Pair.Key), FName(*Target)); }
			}
			Node.NextNodeId = FName(*Next);
			if (!Node.SubDialogueAsset.IsValid())
			{
				OutError = FString::Printf(TEXT("SubDialogue '%s' has an invalid asset path."), *NodeId);
				return false;
			}
		}
		else if (Type == TEXT("Fork") || Type == TEXT("Parallel"))
		{
			Node.Type = Type == TEXT("Fork") ? ETerDialogueNodeType::Fork : ETerDialogueNodeType::Parallel;
			const TArray<TSharedPtr<FJsonValue>>* Targets = nullptr; FString Join;
			if (SourceSchemaVersion < 9 || !NodeObject->TryGetArrayField(TEXT("lanes"), Targets)
				|| !NodeObject->TryGetStringField(TEXT("join"), Join) || Join.IsEmpty())
			{ OutError = TEXT("Fork/Parallel requires schemaVersion 9, lanes and join."); return false; }
			for (const auto& Target : *Targets)
			{
				FString Id;
				if (!Target.IsValid() || Target->Type != EJson::String || !Target->TryGetString(Id) || Id.IsEmpty())
				{ OutError = TEXT("Parallel lane entries must be non-empty node ID strings."); return false; }
				Node.ParallelTargets.Add(FName(*Id));
			}
			Node.JoinNodeId = FName(*Join);
		}
		else if (Type == TEXT("Join") || Type == TEXT("Merge"))
		{
			Node.Type = Type == TEXT("Join") ? ETerDialogueNodeType::Join : ETerDialogueNodeType::Merge;
			FString Next;
			if (SourceSchemaVersion < 9 || !NodeObject->TryGetStringField(TEXT("next"), Next) || Next.IsEmpty())
			{ OutError = TEXT("Join/Merge requires schemaVersion 9 and next."); return false; }
			Node.NextNodeId = FName(*Next);
		}
		else if (Type == TEXT("SetUIVisibility"))
		{
			Node.Type = ETerDialogueNodeType::SetUIVisibility;
			FString Next;
			const TSharedPtr<FJsonValue> VisibleValue = NodeObject->Values.FindRef(TEXT("visible"));
			if (SourceSchemaVersion < 8 || !VisibleValue.IsValid() || VisibleValue->Type != EJson::Boolean
				|| !NodeObject->TryGetBoolField(TEXT("visible"), Node.bUIVisible)
				|| !TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("next"), Next, OutError))
			{ OutError = TEXT("SetUIVisibility requires schemaVersion 8, boolean visible and next."); return false; }
			Node.NextNodeId = FName(*Next);
		}
		else if (Type == TEXT("Delay"))
		{
			Node.Type = ETerDialogueNodeType::Delay;
			FString Next; double Seconds = 0;
			const TSharedPtr<FJsonValue> SecondsValue = NodeObject->Values.FindRef(TEXT("seconds"));
			if (SourceSchemaVersion < 7 || !SecondsValue.IsValid() || SecondsValue->Type != EJson::Number
				|| !NodeObject->TryGetNumberField(TEXT("seconds"), Seconds)
				|| !FMath::IsFinite(Seconds) || Seconds < 0 || Seconds > MAX_flt
				|| !TerDialogueCompilerPrivate::ReadRequiredString(NodeObject, TEXT("next"), Next, OutError))
			{ OutError = TEXT("Delay requires schemaVersion 7, finite non-negative seconds and next."); return false; }
			Node.DelaySeconds = static_cast<float>(Seconds);
			Node.NextNodeId = FName(*Next);
		}
		else if (Type == TEXT("Return"))
		{
			Node.Type = ETerDialogueNodeType::Return;
		}
		else if (Type == TEXT("End"))
		{
			Node.Type = ETerDialogueNodeType::End;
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

FTerDialogueCompileOutput FTerDialogueCompiler::CompileFile(
	const FTerDialogueRule& Rule,
	const FString& SourcePath,
	FNKMLocalizationPublishTransaction* Transaction)
{
	FNKMLocalizationPublishTransaction LocalTransaction;
	FNKMLocalizationPublishTransaction& Publication = Transaction ? *Transaction : LocalTransaction;
	FTerDialogueCompileOutput Output;
	if (!Publication.Begin(Output.Error)) { return Output; }
	if (FNKMLocalizationOneClickPipelineTask::IsRunning())
	{ Output.Error = TEXT("Wait for Build All Localization before compiling Dialogue assets."); return Output; }
	Output.RuleId = Rule.Id;
	Output.SourcePath = TerDialogueCompilerPrivate::ResolveProjectPath(SourcePath);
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
	FTerDialogueProjectSchema Schema;
	if (!LoadProjectSchema(Rule, Schema, Output.Error))
	{
		return Output;
	}
	Output.SchemaHash = Schema.SchemaHash;

	TStrongObjectPtr<UTerDialogueScriptDataAsset> ParsedAsset(
		NewObject<UTerDialogueScriptDataAsset>(GetTransientPackage()));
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
	if (!TerDialogueCompilerPrivate::ResolveSpeakers(Rule, SpeakerIds, *ParsedAsset, Output.Error, Publication))
	{
		return Output;
	}
	for (const auto& SpeakerRef : ParsedAsset->SpeakerAssets)
	{
		const UTerDialogueSpeakerDataAsset* Speaker = SpeakerRef.Get();
		if (!Speaker || Speaker->DisplayNameText.TableId != Rule.LocalizationDomain
			|| !Speaker->DisplayNameText.Key.Equals(Speaker->SpeakerId.ToString() + TEXT(".DisplayName"), ESearchCase::CaseSensitive)) { continue; }
		auto& Record = Output.LocalizationRecords.AddDefaulted_GetRef();
		Record.Domain = Rule.LocalizationDomain;
		Record.TextId = FName(*Speaker->DisplayNameText.Key);
		Record.Source = Speaker->SpeakerId.ToString();
		Record.SpeakerId = Speaker->SpeakerId;
		Record.bSpeakerDisplayName = true;
	}

	UTerDialogueScriptDataAsset* ExistingAsset = LoadObject<UTerDialogueScriptDataAsset>(
		nullptr, *Output.GeneratedAssetPath);
#if WITH_EDITORONLY_DATA
	if (ExistingAsset
		&& !ExistingAsset->GetPackage()->IsDirty()
		&& FPackageName::DoesPackageExist(ExistingAsset->GetPackage()->GetName())
		&& ExistingAsset->GeneratedSourceHash == Output.SourceHash
		&& ExistingAsset->GeneratedSchemaHash == Output.SchemaHash
		&& ExistingAsset->GeneratedCompilerVersion == CompilerVersion
		&& ExistingAsset->GeneratedRuleId == Rule.Id
		&& ExistingAsset->GeneratedAssetPath == Output.GeneratedAssetPath
		&& ExistingAsset->LocalizationTableId == ParsedAsset->LocalizationTableId
		&& ExistingAsset->SpeakerAssets == ParsedAsset->SpeakerAssets)
	{
		Output.Result = ETerDialogueCompileResult::UpToDate;
		if (!LocalTransaction.Commit(&Output.Error)) { Output.Result = ETerDialogueCompileResult::Failed; }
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
	const FString PackageFilename = FPackageName::LongPackageNameToFilename(
		PackageName, FPackageName::GetAssetPackageExtension());
	if (!ExistingAsset && FPackageName::DoesPackageExist(PackageName))
	{
		Output.Error = TEXT("Dialogue output package is occupied by another asset type: ") + PackageName;
		return Output;
	}
	if (ExistingAsset && ExistingAsset->GetPackage()->IsDirty())
	{
		Output.Error = TEXT("Save or reload unsaved generated Dialogue changes before compiling: ") + PackageName;
		return Output;
	}
	if (!TerDialogueCompilerPrivate::PrepareFileForWrite(PackageFilename, Output.Error)) { return Output; }
	UPackage* Package = ExistingAsset ? ExistingAsset->GetPackage() : CreatePackage(*PackageName);
	if (!Package)
	{
		Output.Error = FString::Printf(TEXT("Failed to create package '%s'."), *PackageName);
		return Output;
	}
	Package->FullyLoad();

	bool bCreatedAsset = false;
	UTerDialogueScriptDataAsset* GeneratedAsset = ExistingAsset;
	if (!GeneratedAsset)
	{
		GeneratedAsset = NewObject<UTerDialogueScriptDataAsset>(
			Package, *AssetName, RF_Public | RF_Standalone);
		bCreatedAsset = true;
	}
	if (!Publication.CaptureAsset(GeneratedAsset, bCreatedAsset, Output.Error)) { return Output; }

	GeneratedAsset->Modify();
	TerDialogueCompilerPrivate::ApplyCompiledAsset(*ParsedAsset, *GeneratedAsset);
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

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.SaveFlags = SAVE_NoError;
	if (!UPackage::SavePackage(Package, GeneratedAsset, *PackageFilename, SaveArgs))
	{
		Output.Error = FString::Printf(TEXT("Failed to save generated asset '%s'."), *PackageFilename);
		return Output;
	}

	if (bCreatedAsset)
	{
		FAssetRegistryModule::AssetCreated(GeneratedAsset);
	}
	if (!Publication.RecordFileWrite(PackageFilename, Output.Error)) { return Output; }
	Output.Result = ETerDialogueCompileResult::Succeeded;
	if (!LocalTransaction.Commit(&Output.Error)) { Output.Result = ETerDialogueCompileResult::Failed; }
	return Output;
}

namespace
{
	bool ValidateDialogueOwnership(const FTerDialogueRuleSet& RuleSet, FString& OutError)
	{
		TMap<FName, FString> DialogueSources;
		TMap<FString, FString> TextSources;
		for (const FTerDialogueRule& Rule : RuleSet.Rules)
		{
			TArray<FString> Sources;
			if (!FTerDialogueCompiler::DiscoverSources(Rule, Sources, OutError)) { return false; }
			for (const FString& Source : Sources)
			{
				FString Json;
				TStrongObjectPtr<UTerDialogueScriptDataAsset> Parsed(NewObject<UTerDialogueScriptDataAsset>());
				TArray<FName> Speakers;
				TArray<FTerDialogueLocalizationSourceRecord> Records;
				if (!FFileHelper::LoadFileToString(Json, *Source)
					|| !FTerDialogueCompiler::ParseSource(Json, Rule, *Parsed, Speakers, Records, OutError)) { return false; }
				if (const FString* Existing = DialogueSources.Find(Parsed->DialogueId))
				{
					OutError = FString::Printf(TEXT("DialogueId '%s' is shared by '%s' and '%s'."), *Parsed->DialogueId.ToString(), **Existing, *Source);
					return false;
				}
				DialogueSources.Add(Parsed->DialogueId, Source);
				for (const auto& Record : Records)
				{
					const FString Identity = Record.Domain.ToString() + TEXT("::") + Record.TextId.ToString();
					if (const FString* Existing = TextSources.Find(Identity))
					{
						OutError = FString::Printf(TEXT("Localization key '%s' is shared by '%s' and '%s'."), *Identity, **Existing, *Source);
						return false;
					}
					TextSources.Add(Identity, Source);
				}
			}
		}
		return true;
	}
}

bool FTerDialogueCompiler::CompileRuleSet(
	const FTerDialogueRuleSet& RuleSet,
	TArray<FTerDialogueCompileOutput>& OutResults,
	FString& OutError,
	FNKMLocalizationPublishTransaction* Transaction)
{
	FNKMLocalizationPublishTransaction LocalTransaction;
	FNKMLocalizationPublishTransaction& Publication = Transaction ? *Transaction : LocalTransaction;
	OutResults.Reset();
	if (!Publication.Begin(OutError)) { return false; }
	if (!ValidateDialogueOwnership(RuleSet, OutError)) { return false; }
	TMap<FString, FString> SourceByGeneratedPath;
	TArray<TPair<const FTerDialogueRule*, FString>> PendingSources;
	for (const FTerDialogueRule& Rule : RuleSet.Rules)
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
	for (const TPair<const FTerDialogueRule*, FString>& PendingSource : PendingSources)
	{
		FTerDialogueCompileOutput& Result = OutResults.Add_GetRef(
			CompileFile(*PendingSource.Key, PendingSource.Value, &Publication));
		if (Result.Result == ETerDialogueCompileResult::Failed)
		{
			bAllSucceeded = false;
			break;
		}
	}
	if (!bAllSucceeded)
	{
		OutError = TEXT("One or more dialogue sources failed to compile.");
	}
	if (bAllSucceeded) { bAllSucceeded = LocalTransaction.Commit(&OutError); }
	return bAllSucceeded;
}

bool FTerDialogueCompiler::CompileSource(
	const FTerDialogueRuleSet& RuleSet,
	const int32 RuleIndex,
	const FString& SourcePath,
	FTerDialogueCompileOutput& OutResult,
	FString& OutError,
	FNKMLocalizationPublishTransaction* Transaction)
{
	if (!RuleSet.Rules.IsValidIndex(RuleIndex))
	{
		OutError = TEXT("Dialogue source references an invalid rule index.");
		return false;
	}

	const FString RequestedSource = TerDialogueCompilerPrivate::ResolveProjectPath(SourcePath);
	if (!ValidateDialogueOwnership(RuleSet, OutError)) { return false; }
	TMap<FString, FString> SourceByGeneratedPath;
	bool bRegistered = false;
	for (int32 CurrentRuleIndex = 0; CurrentRuleIndex < RuleSet.Rules.Num(); ++CurrentRuleIndex)
	{
		const FTerDialogueRule& Rule = RuleSet.Rules[CurrentRuleIndex];
		TArray<FString> Sources;
		if (!DiscoverSources(Rule, Sources, OutError))
		{
			return false;
		}
		for (const FString& DiscoveredSource : Sources)
		{
			const FString ResolvedSource = TerDialogueCompilerPrivate::ResolveProjectPath(DiscoveredSource);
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

	OutResult = CompileFile(RuleSet.Rules[RuleIndex], RequestedSource, Transaction);
	if (OutResult.Result == ETerDialogueCompileResult::Failed)
	{
		OutError = OutResult.Error;
		return false;
	}
	return true;
}

bool FTerDialogueCompiler::FindStaleGeneratedAssets(
	const FTerDialogueRuleSet& RuleSet,
	TArray<FString>& OutObjectPaths,
	FString& OutError)
{
	OutObjectPaths.Reset();
	TSet<FString> RegisteredSources;
	TSet<FName> RuleIds;
	for (const FTerDialogueRule& Rule : RuleSet.Rules)
	{
		RuleIds.Add(Rule.Id);
		TArray<FString> Sources;
		if (!DiscoverSources(Rule, Sources, OutError))
		{
			return false;
		}
		for (const FString& Source : Sources)
		{
			RegisteredSources.Add(TerDialogueCompilerPrivate::ResolveProjectPath(Source).ToLower());
		}
	}

	TArray<FAssetData> Assets;
	FAssetRegistryModule::GetRegistry().GetAssetsByClass(
		UTerDialogueScriptDataAsset::StaticClass()->GetClassPathName(), Assets, true);
	for (const FAssetData& AssetData : Assets)
	{
		const UTerDialogueScriptDataAsset* Asset = Cast<UTerDialogueScriptDataAsset>(AssetData.GetAsset());
		if (!Asset || Asset->GeneratedSourcePath.IsEmpty() || !RuleIds.Contains(Asset->GeneratedRuleId))
		{
			continue;
		}
		const FString SourcePath = TerDialogueCompilerPrivate::ResolveProjectPath(Asset->GeneratedSourcePath).ToLower();
		if (!RegisteredSources.Contains(SourcePath) || !FPaths::FileExists(SourcePath))
		{
			OutObjectPaths.Add(AssetData.GetObjectPathString());
		}
	}
	OutObjectPaths.Sort();
	return true;
}
