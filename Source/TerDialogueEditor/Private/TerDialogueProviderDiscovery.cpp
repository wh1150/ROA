#include "TerDialogueProviderDiscovery.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Blueprint/BlueprintSupport.h"
#include "Dialogue/TerDialogueContext.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Engine/Blueprint.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "UObject/UObjectIterator.h"

#define LOCTEXT_NAMESPACE "TerDialogueProviderDiscovery"

namespace
{
	FTopLevelAssetPath GetGeneratedClassPath(const FAssetData& Asset)
	{
		FString ExportPath;
		if (!Asset.GetTagValue(FBlueprintTags::GeneratedClassPath, ExportPath))
		{
			return FTopLevelAssetPath();
		}
		return FTopLevelAssetPath(FPackageName::ExportTextPathToObjectPath(ExportPath));
	}

	bool DirectlyImplementsProviderInterface(const FAssetData& Asset)
	{
		FString ImplementedInterfaces;
		return Asset.GetTagValue(FBlueprintTags::ImplementedInterfaces, ImplementedInterfaces)
			&& ImplementedInterfaces.Contains(UTerDialogueContextProvider::StaticClass()->GetPathName());
	}

	FName MakeUniqueProviderId(const FName AssetName, TSet<FName>& UsedIds)
	{
		FName Candidate = AssetName;
		for (int32 Suffix = 2; UsedIds.Contains(Candidate); ++Suffix)
		{
			Candidate = FName(*FString::Printf(TEXT("%s_%d"), *AssetName.ToString(), Suffix));
		}
		UsedIds.Add(Candidate);
		return Candidate;
	}
}

void FTerDialogueProviderDiscovery::GetProviderCandidates(
	TArray<FTerDialogueProviderCandidate>& OutCandidates)
{
	OutCandidates.Reset();
	const UTerDialogueSettings* Settings = GetDefault<UTerDialogueSettings>();
	TSet<FName> UsedIds;
	TSet<FSoftObjectPath> RegisteredClasses;
	for (const FTerDialogueProviderRegistration& Registration : Settings->Providers)
	{
		if (Registration.ProviderId.IsNone())
		{
			continue;
		}

		FTerDialogueProviderCandidate& Candidate = OutCandidates.AddDefaulted_GetRef();
		Candidate.ProviderId = Registration.ProviderId;
		Candidate.ProviderClass = Registration.ProviderClass;
		Candidate.SourceAsset = Registration.ProviderClass.ToSoftObjectPath();
		Candidate.bRegistered = true;
		UsedIds.Add(Registration.ProviderId);
		if (!Registration.ProviderClass.IsNull())
		{
			RegisteredClasses.Add(Registration.ProviderClass.ToSoftObjectPath());
		}
	}

	IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(
		TEXT("AssetRegistry")).Get();
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(TEXT("/Game")));
	Filter.ClassPaths.Add(UBlueprint::StaticClass()->GetClassPathName());
	Filter.bRecursivePaths = true;
	Filter.bRecursiveClasses = true;
	TArray<FAssetData> BlueprintAssets;
	AssetRegistry.GetAssets(Filter, BlueprintAssets);

	TArray<FTopLevelAssetPath> ProviderBaseClasses;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		if (It->HasAnyClassFlags(CLASS_Native)
			&& It->ImplementsInterface(UTerDialogueContextProvider::StaticClass()))
		{
			ProviderBaseClasses.Add(It->GetClassPathName());
		}
	}

	TSet<FTopLevelAssetPath> CompatibleClassPaths;
	AssetRegistry.GetDerivedClassNames(ProviderBaseClasses, TSet<FTopLevelAssetPath>(), CompatibleClassPaths);

	TArray<FTopLevelAssetPath> BlueprintInterfaceClasses;
	for (const FAssetData& Asset : BlueprintAssets)
	{
		if (DirectlyImplementsProviderInterface(Asset))
		{
			const FTopLevelAssetPath GeneratedClassPath = GetGeneratedClassPath(Asset);
			if (!GeneratedClassPath.IsNull())
			{
				CompatibleClassPaths.Add(GeneratedClassPath);
				BlueprintInterfaceClasses.Add(GeneratedClassPath);
			}
		}
	}
	if (!BlueprintInterfaceClasses.IsEmpty())
	{
		TSet<FTopLevelAssetPath> InterfaceDescendants;
		AssetRegistry.GetDerivedClassNames(
			BlueprintInterfaceClasses, TSet<FTopLevelAssetPath>(), InterfaceDescendants);
		CompatibleClassPaths.Append(InterfaceDescendants);
	}

	BlueprintAssets.Sort([](const FAssetData& Left, const FAssetData& Right)
	{
		return Left.PackageName.LexicalLess(Right.PackageName);
	});
	for (const FAssetData& Asset : BlueprintAssets)
	{
		const FTopLevelAssetPath GeneratedClassPath = GetGeneratedClassPath(Asset);
		if (GeneratedClassPath.IsNull() || !CompatibleClassPaths.Contains(GeneratedClassPath))
		{
			continue;
		}

		const FSoftObjectPath ProviderClassPath(GeneratedClassPath.ToString());
		if (RegisteredClasses.Contains(ProviderClassPath))
		{
			continue;
		}

		FTerDialogueProviderCandidate& Candidate = OutCandidates.AddDefaulted_GetRef();
		Candidate.ProviderId = MakeUniqueProviderId(Asset.AssetName, UsedIds);
		Candidate.ProviderClass = TSoftClassPtr<UObject>(ProviderClassPath);
		Candidate.SourceAsset = Asset.GetSoftObjectPath();
	}

	OutCandidates.StableSort([](
		const FTerDialogueProviderCandidate& Left,
		const FTerDialogueProviderCandidate& Right)
	{
		if (Left.bRegistered != Right.bRegistered)
		{
			return Left.bRegistered;
		}
		return Left.ProviderId.LexicalLess(Right.ProviderId);
	});
}

bool FTerDialogueProviderDiscovery::RegisterDiscoveredProvider(
	const FName ProviderId,
	const TSoftClassPtr<UObject>& ProviderClass,
	FText& OutError)
{
	OutError = FText::GetEmpty();
	if (ProviderId.IsNone() || ProviderClass.IsNull())
	{
		OutError = LOCTEXT("InvalidProvider", "The discovered provider has no valid ID or class.");
		return false;
	}

	UTerDialogueSettings* Settings = GetMutableDefault<UTerDialogueSettings>();
	if (const FTerDialogueProviderRegistration* Existing = Settings->FindProvider(ProviderId))
	{
		if (Existing->ProviderClass.ToSoftObjectPath() == ProviderClass.ToSoftObjectPath())
		{
			return true;
		}
		OutError = FText::Format(
			LOCTEXT("DuplicateProviderId", "Provider ID '{0}' is already assigned to another class."),
			FText::FromName(ProviderId));
		return false;
	}

	if (Settings->Providers.ContainsByPredicate([&ProviderClass](
		const FTerDialogueProviderRegistration& Registration)
	{
		return Registration.ProviderClass.ToSoftObjectPath() == ProviderClass.ToSoftObjectPath();
	}))
	{
		OutError = LOCTEXT("DuplicateProviderClass", "This provider class is already registered with another ID.");
		return false;
	}

	UClass* LoadedClass = ProviderClass.LoadSynchronous();
	if (!LoadedClass || !LoadedClass->ImplementsInterface(UTerDialogueContextProvider::StaticClass()))
	{
		OutError = LOCTEXT("InvalidProviderClass", "The selected Blueprint does not implement TerDialogueContextProvider.");
		return false;
	}

	FTerDialogueProviderRegistration& Registration = Settings->Providers.AddDefaulted_GetRef();
	Registration.ProviderId = ProviderId;
	Registration.ProviderClass = ProviderClass;
	if (!Settings->TryUpdateDefaultConfigFile())
	{
		Settings->Providers.Pop();
		OutError = LOCTEXT("ProviderConfigWriteFailed", "Could not save the provider registration to DefaultGame.ini.");
		return false;
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
