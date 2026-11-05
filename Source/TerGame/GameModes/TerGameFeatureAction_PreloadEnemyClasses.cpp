#include "GameModes/TerGameFeatureAction_PreloadEnemyClasses.h"

#include "AbilitySystemInterface.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFeaturesSubsystemSettings.h"
#include "GameFramework/Pawn.h"
#include "TerLogChannels.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

void UTerGameFeatureAction_PreloadEnemyClasses::OnGameFeatureActivatingAsync(
	FGameFeatureActivatingContext& Context, FSimpleDelegate OnComplete)
{
	Super::OnGameFeatureActivating(Context);
	const FGameFeatureStateChangeContext ChangeContext(Context);
	TArray<FSoftObjectPath> Paths;
	for (const TSoftClassPtr<APawn>& Class : EnemyClasses) Paths.AddUnique(Class.ToSoftObjectPath());
	if (Paths.IsEmpty() || Paths.Contains(FSoftObjectPath()))
	{
		UE_LOG(LogTerExperience, Error, TEXT("Enemy preload requires nonempty, valid classes; Experience loading failed."));
		FailActivation(ChangeContext, FString::Printf(TEXT("Enemy preload requires nonempty, valid classes; Experience loading failed.")));
		return;
	}
	TSharedPtr<FStreamableHandle>& Handle = ActiveLoads.FindOrAdd(ChangeContext);
	if (Handle) Handle->CancelHandle();
	Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateWeakLambda(this, [this, ChangeContext, OnComplete]()
		{
			if (!ActiveLoads.Contains(ChangeContext)) return;
			for (const TSoftClassPtr<APawn>& SoftClass : EnemyClasses)
			{
				const UClass* Class = SoftClass.Get();
				if (!Class || !Class->IsChildOf(APawn::StaticClass()) ||
					Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated) || !Class->ImplementsInterface(UAbilitySystemInterface::StaticClass()))
				{
					UE_LOG(LogTerExperience, Error, TEXT("Enemy preload failed for %s; expected a concrete Pawn with AbilitySystemInterface. Experience loading failed."), *SoftClass.ToString());
					FailActivation(ChangeContext, FString::Printf(TEXT("Enemy preload failed for %s; expected a concrete Pawn with AbilitySystemInterface. Experience loading failed."), *SoftClass.ToString()));
					return;
				}
			}
			OnComplete.ExecuteIfBound();
		}), FStreamableManager::AsyncLoadHighPriority, false, true, TEXT("Enemy Experience Preload"));
	if (Handle)
	{
		Handle->StartStalledHandle();
	}
	else
	{
		UE_LOG(LogTerExperience, Error, TEXT("Could not start enemy preload; Experience loading failed."));
		FailActivation(ChangeContext, FString::Printf(TEXT("Could not start enemy preload; Experience loading failed.")));
	}
}

void UTerGameFeatureAction_PreloadEnemyClasses::OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context)
{
	TSharedPtr<FStreamableHandle> Handle;
	if (ActiveLoads.RemoveAndCopyValue(Context, Handle) && Handle)
	{
		Handle->CancelHandle();
		Handle->ReleaseHandle();
	}
	Super::OnGameFeatureDeactivating(Context);
}

#if WITH_EDITORONLY_DATA
void UTerGameFeatureAction_PreloadEnemyClasses::AddAdditionalAssetBundleData(FAssetBundleData& AssetBundleData)
{
	Super::AddAdditionalAssetBundleData(AssetBundleData);
	for (const TSoftClassPtr<APawn>& Class : EnemyClasses)
	{
		const FSoftObjectPath Path = Class.ToSoftObjectPath();
		// Mounted Game Feature paths are handled by the async activation action above.
		if (Path.ToString().StartsWith(TEXT("/Game/")) || Path.ToString().StartsWith(TEXT("/Engine/")))
		{
			AssetBundleData.AddBundleAsset(UGameFeaturesSubsystemSettings::LoadStateClient, Path.GetAssetPath());
			AssetBundleData.AddBundleAsset(UGameFeaturesSubsystemSettings::LoadStateServer, Path.GetAssetPath());
		}
	}
}
#endif

#if WITH_EDITOR
EDataValidationResult UTerGameFeatureAction_PreloadEnemyClasses::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	TSet<FSoftObjectPath> Seen;
	if (EnemyClasses.IsEmpty())
	{
		Context.AddError(NSLOCTEXT("TerEnemySpawner", "EmptyPreload", "Enemy preload requires at least one class."));
		Result = EDataValidationResult::Invalid;
	}
	for (const TSoftClassPtr<APawn>& SoftClass : EnemyClasses)
	{
		UClass* Class = SoftClass.LoadSynchronous(); // Editor validation only.
		if (!Class || !Class->IsChildOf(APawn::StaticClass()) ||
			Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated) ||
			!Class->ImplementsInterface(UAbilitySystemInterface::StaticClass()) || Seen.Contains(SoftClass.ToSoftObjectPath()))
		{
			Context.AddError(FText::Format(NSLOCTEXT("TerEnemySpawner", "InvalidPreloadClass", "Enemy preload entry '{0}' must be a unique, concrete Pawn class with AbilitySystemInterface."), FText::FromString(SoftClass.ToString())));
			Result = EDataValidationResult::Invalid;
		}
		Seen.Add(SoftClass.ToSoftObjectPath());
	}
	return CombineDataValidationResults(Result, EDataValidationResult::Valid);
}
#endif
