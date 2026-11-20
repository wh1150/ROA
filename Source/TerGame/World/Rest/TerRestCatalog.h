#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerRestCatalog.generated.h"

class UWorld;

USTRUCT(BlueprintType)
struct TERGAME_API FTerRestRegionInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(Categories="Ter.Region"))
	FGameplayTag Region;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FText DisplayName;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerRestCatalogEntry
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	FGuid RestId;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UWorld> Map;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	FName LevelPackage;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	FVector Location = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly)
	bool bMissingFromSource = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(Categories="Ter.Region"))
	FGameplayTag Region;
};

UCLASS()
class TERGAME_API UTerRestCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
#if WITH_EDITORONLY_DATA
	UPROPERTY(EditAnywhere, Category="Rest Catalog")
	TArray<TSoftObjectPtr<UWorld>> SourceMaps;
#endif

	UPROPERTY(EditAnywhere, Category="Rest Catalog")
	TArray<FTerRestRegionInfo> Regions;

	UPROPERTY(EditAnywhere, EditFixedSize, Category="Rest Catalog")
	TArray<FTerRestCatalogEntry> Entries;

	const FTerRestCatalogEntry* FindEntry(const FGuid& RestId) const;
	const FTerRestRegionInfo* FindRegion(const FGameplayTag& Region) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
