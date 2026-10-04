#include "NKMLocalizationTargetManager.h"

#include "LocalizationConfigurationScript.h"
#include "LocalizationSettings.h"
#include "LocalizationTargetTypes.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Serialization/Csv/CsvParser.h"
#include "NKMLocalizationSettings.h"

namespace
{
	bool AreCulturesSynchronized(
		const FLocalizationTargetSettings& TargetSettings,
		const UNKMLocalizationSettings& NKMSettings)
	{
		if (TargetSettings.NativeCultureIndex != 0
			|| TargetSettings.SupportedCulturesStatistics.Num() != NKMSettings.SupportedCultures.Num())
		{
			return false;
		}

		for (int32 Index = 0; Index < NKMSettings.SupportedCultures.Num(); ++Index)
		{
			if (TargetSettings.SupportedCulturesStatistics[Index].CultureName != NKMSettings.SupportedCultures[Index])
			{
				return false;
			}
		}
		return true;
	}

	TArray<FString> MakeGatherIncludePatterns(const UNKMLocalizationSettings& Settings)
	{
		TArray<FString> Patterns;
		for (FString Root : Settings.GetGatherAssetRoots())
		{
			Root.RemoveFromStart(TEXT("/Game/"));
			Patterns.Add(TEXT("Content/") + Root + TEXT("/*"));
		}
		return Patterns;
	}

	bool IsGatherSynchronized(
		const FLocalizationTargetSettings& TargetSettings,
		const UNKMLocalizationSettings& NKMSettings)
	{
		const TArray<FString> ExpectedPatterns = MakeGatherIncludePatterns(NKMSettings);
		if (TargetSettings.GatherFromPackages.IncludePathWildcards.Num() != ExpectedPatterns.Num()) { return false; }
		for (int32 Index = 0; Index < ExpectedPatterns.Num(); ++Index)
		{
			const auto& Path = TargetSettings.GatherFromPackages.IncludePathWildcards[Index];
			if (Path.PathRoot != ELocalizationGatherPathRoot::Project || Path.Pattern != ExpectedPatterns[Index]) { return false; }
		}
		return !TargetSettings.GatherFromTextFiles.IsEnabled
			&& TargetSettings.GatherFromPackages.IsEnabled
			&& TargetSettings.GatherFromPackages.FileExtensions.Num() == 1
			&& TargetSettings.GatherFromPackages.FileExtensions[0].Pattern == TEXT("uasset")
			&& !TargetSettings.GatherFromMetaData.IsEnabled;
	}

	void SynchronizeCultures(
		FLocalizationTargetSettings& TargetSettings,
		const UNKMLocalizationSettings& NKMSettings)
	{
		TMap<FString, uint32> ExistingWordCounts;
		for (const FCultureStatistics& Culture : TargetSettings.SupportedCulturesStatistics)
		{
			ExistingWordCounts.Add(Culture.CultureName, Culture.WordCount);
		}

		TargetSettings.SupportedCulturesStatistics.Reset(NKMSettings.SupportedCultures.Num());
		for (const FString& CultureName : NKMSettings.SupportedCultures)
		{
			FCultureStatistics& Culture = TargetSettings.SupportedCulturesStatistics.AddDefaulted_GetRef();
			Culture.CultureName = CultureName;
			Culture.WordCount = ExistingWordCounts.FindRef(CultureName);
		}
		TargetSettings.NativeCultureIndex = 0;
	}

	void SynchronizeGather(
		FLocalizationTargetSettings& TargetSettings,
		const UNKMLocalizationSettings& NKMSettings)
	{
		TargetSettings.GatherFromTextFiles = FGatherTextFromTextFilesConfiguration();
		TargetSettings.GatherFromTextFiles.IsEnabled = false;

		TargetSettings.GatherFromPackages = FGatherTextFromPackagesConfiguration();
		TargetSettings.GatherFromPackages.IncludePathWildcards.Reset();
		for (const FString& Pattern : MakeGatherIncludePatterns(NKMSettings))
		{
			FGatherTextIncludePath& IncludePath = TargetSettings.GatherFromPackages.IncludePathWildcards.AddDefaulted_GetRef();
			IncludePath.PathRoot = ELocalizationGatherPathRoot::Project;
			IncludePath.Pattern = Pattern;
		}
		TargetSettings.GatherFromPackages.FileExtensions.Reset();
		FGatherTextFileExtension& Extension = TargetSettings.GatherFromPackages.FileExtensions.AddDefaulted_GetRef();
		Extension.Pattern = TEXT("uasset");

		TargetSettings.GatherFromMetaData = FGatherTextFromMetaDataConfiguration();
		TargetSettings.GatherFromMetaData.IsEnabled = false;
	}
}

bool FNKMLocalizationTargetManager::EnsureTarget(
	FNKMLocalizationResult& OutResult,
	FNKMLocalizationTargetSyncReport* OutReport,
	const bool bGenerateConfigs)
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	ULocalizationTargetSet* TargetSet = ULocalizationSettings::GetGameTargetSet();
	if (!Settings || !TargetSet)
	{
		OutResult.AddError(TEXT("NKMLOC_TARGET_UNAVAILABLE"), TEXT("Unreal game localization target settings are unavailable."));
		return false;
	}

	TArray<ULocalizationTarget*> MatchingTargets;
	for (ULocalizationTarget* Target : TargetSet->TargetObjects)
	{
		if (Target && Target->Settings.Name == Settings->LocalizationTargetName)
		{
			MatchingTargets.Add(Target);
		}
	}
	if (MatchingTargets.Num() > 1)
	{
		OutResult.AddError(
			TEXT("NKMLOC_TARGET_DUPLICATE"),
			FString::Printf(TEXT("Unreal Localization Dashboard contains multiple targets named '%s'."), *Settings->LocalizationTargetName));
		return false;
	}

	bool bCreated = false;
	ULocalizationTarget* Target = MatchingTargets.IsEmpty() ? nullptr : MatchingTargets[0];
	if (!Target && Settings->GetAppliedLocalizationTargetName() != Settings->LocalizationTargetName)
	{
		const TObjectPtr<ULocalizationTarget>* PreviousTarget = TargetSet->TargetObjects.FindByPredicate(
			[Settings](const ULocalizationTarget* Candidate)
			{
				return Candidate && Candidate->Settings.Name == Settings->GetAppliedLocalizationTargetName();
			});
		Target = PreviousTarget ? PreviousTarget->Get() : nullptr;
	}
	if (!Target)
	{
		Target = NewObject<ULocalizationTarget>(TargetSet);
		TargetSet->TargetObjects.Add(Target);
		bCreated = true;
	}

	const bool bUpdated = bCreated
		|| !Target->Settings.Guid.IsValid()
		|| Target->Settings.Name != Settings->LocalizationTargetName
		|| !AreCulturesSynchronized(Target->Settings, *Settings)
		|| !IsGatherSynchronized(Target->Settings, *Settings);
	if (!Target->Settings.Guid.IsValid())
	{
		Target->Settings.Guid = FGuid::NewGuid();
	}
	Target->Settings.Name = Settings->LocalizationTargetName;
	SynchronizeCultures(Target->Settings, *Settings);
	SynchronizeGather(Target->Settings, *Settings);
	RefreshTargetStatus(*Target);

	if (bUpdated)
	{
		TargetSet->PostEditChange();
	}
	// Dashboard refresh must not overwrite managed Ter paths with Unreal's defaults.
	if (bGenerateConfigs) { LocalizationConfigurationScript::GenerateAllConfigFiles(Target); }

	const TArray<FString> ConfigPaths = LocalizationConfigurationScript::GetConfigPaths(Target);
	for (const FString& ConfigPath : ConfigPaths)
	{
		if (bGenerateConfigs && !FPaths::FileExists(ConfigPath))
		{
			OutResult.AddError(
				TEXT("NKMLOC_TARGET_CONFIG_MISSING"),
				FString::Printf(TEXT("Unreal failed to generate localization target config '%s'."), *ConfigPath));
			return false;
		}
	}

	if (OutReport)
	{
		OutReport->TargetName = Settings->LocalizationTargetName;
		OutReport->bCreated = bCreated;
		OutReport->bUpdated = bUpdated;
		OutReport->ConfigPaths = ConfigPaths;
	}
	return true;
}

void FNKMLocalizationTargetManager::RefreshTargetStatus(ULocalizationTarget& Target)
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	if (Target.Settings.Name != Settings->LocalizationTargetName)
	{
		Target.UpdateWordCountsFromCSV();
		Target.UpdateStatusFromConflictReport();
		return;
	}
	const FString Root = FPaths::ProjectDir() / Settings->GetNormalizedLocalizationTargetRoot();
	FString Csv;
	const bool bLoaded = FFileHelper::LoadFileToString(Csv, *(Root / (Target.Settings.Name + TEXT(".csv"))));
	FCsvParser Parser(Csv);
	const auto& Rows = Parser.GetRows();
	for (FCultureStatistics& Culture : Target.Settings.SupportedCulturesStatistics)
	{
		Culture.WordCount = 0;
		if (!bLoaded || Rows.Num() < 2) { continue; }
		for (int32 Column = 0; Column < Rows[0].Num() && Column < Rows.Last().Num(); ++Column)
		{
			if (Culture.CultureName.Equals(Rows[0][Column], ESearchCase::CaseSensitive))
			{
				LexTryParseString(Culture.WordCount, Rows.Last()[Column]);
				break;
			}
		}
	}
	const int64 ConflictSize = IFileManager::Get().FileSize(*(Root / (Target.Settings.Name + TEXT("_Conflicts.txt"))));
	Target.Settings.ConflictStatus = ConflictSize < 0 ? ELocalizationTargetConflictStatus::Unknown
		: ConflictSize == 0 ? ELocalizationTargetConflictStatus::Clear : ELocalizationTargetConflictStatus::ConflictsPresent;
}
