#pragma once

#include "GameModes/TerExperienceActionAsync.h"
#include "GameFeaturesSubsystem.h"
#include "TerGameFeatureAction_PreloadEnemyClasses.generated.h"

class APawn;
struct FStreamableHandle;

/** Loads and retains spawner classes through the existing Experience activation barrier. */
UCLASS(DisplayName="Preload Enemy Classes", EditInlineNew)
class TERGAME_API UTerGameFeatureAction_PreloadEnemyClasses : public UTerExperienceActionAsync
{
	GENERATED_BODY()

public:
	virtual void OnGameFeatureActivatingAsync(FGameFeatureActivatingContext& Context, FSimpleDelegate OnComplete) override;
	virtual void OnGameFeatureDeactivating(FGameFeatureDeactivatingContext& Context) override;
	bool IncludesEnemyClass(const TSoftClassPtr<APawn>& Class) const { return EnemyClasses.Contains(Class); }

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
#if WITH_EDITORONLY_DATA
	virtual void AddAdditionalAssetBundleData(FAssetBundleData& AssetBundleData) override;
#endif

protected:
	const TArray<TSoftClassPtr<APawn>>& GetEnemyClasses() const { return EnemyClasses; }

private:
	UPROPERTY(EditAnywhere, Category="Enemy Preload")
	TArray<TSoftClassPtr<APawn>> EnemyClasses;

	TMap<FGameFeatureStateChangeContext, TSharedPtr<FStreamableHandle>> ActiveLoads;
};
