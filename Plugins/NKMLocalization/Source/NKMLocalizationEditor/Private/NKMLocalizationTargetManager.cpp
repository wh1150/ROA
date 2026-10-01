#include "NKMLocalizationTargetManager.h"

#include "LocalizationConfigurationScript.h"
#include "LocalizationSettings.h"
#include "LocalizationTargetTypes.h"
#include "Misc/Paths.h"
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

	FString MakeGatherIncludePattern(const UNKMLocalizationSettings& Settings)
	{
		FString ContentPath = Settings.GetNormalizedStringTableAssetRoot();
		ContentPath.RemoveFromStart(TEXT("/Game/"));
		return TEXT("Content/") + ContentPath + TEXT("/*");
	}

	bool IsGatherSynchronized(
		const FLocalizationTargetSettings& TargetSettings,
		const UNKMLocalizationSettings& NKMSettings)
	{
		const FString ExpectedPattern = MakeGatherIncludePattern(NKMSettings);
		return !TargetSettings.GatherFromTextFiles.IsEnabled
			&& TargetSettings.GatherFromPackages.IsEnabled
			&& TargetSettings.GatherFromPackages.IncludePathWildcards.Num() == 1
			&& TargetSettings.GatherFromPackages.IncludePathWildcards[0].PathRoot == ELocalizationGatherPathRoot::Project
			&& TargetSettings.GatherFromPackages.IncludePathWildcards[0].Pattern == ExpectedPattern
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
		FGatherTextIncludePath& IncludePath = TargetSettings.GatherFromPackages.IncludePathWildcards.AddDefaulted_GetRef();
		IncludePath.PathRoot = ELocalizationGatherPathRoot::Project;
		IncludePath.Pattern = MakeGatherIncludePattern(NKMSettings);
		TargetSettings.GatherFromPackages.FileExtensions.Reset();
		FGatherTextFileExtension& Extension = TargetSettings.GatherFromPackages.FileExtensions.AddDefaulted_GetRef();
		Extension.Pattern = TEXT("uasset");

		TargetSettings.GatherFromMetaData = FGatherTextFromMetaDataConfiguration();
		TargetSettings.GatherFromMetaData.IsEnabled = false;
	}
}

bool FNKMLocalizationTargetManager::EnsureTarget(
	FNKMLocalizationResult& OutResult,
	FNKMLocalizationTargetSyncReport* OutReport)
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

	if (bUpdated)
	{
		TargetSet->PostEditChange();
	}
	LocalizationConfigurationScript::GenerateAllConfigFiles(Target);

	const TArray<FString> ConfigPaths = LocalizationConfigurationScript::GetConfigPaths(Target);
	for (const FString& ConfigPath : ConfigPaths)
	{
		if (!FPaths::FileExists(ConfigPath))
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
