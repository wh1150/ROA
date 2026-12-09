#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "UObject/SoftObjectPath.h"
#include "TerRestCatalogSubsystem.generated.h"

struct FStreamableHandle;
class UTerRestCatalog;
struct FTerRestCatalogEntry;
struct FGameplayTag;

UCLASS()
class TERGAME_API UTerRestCatalogSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** True once loading finishes, including an absent or failed catalog. */
	bool IsCatalogReady() const;
	void CallOrRegister_OnCatalogReady(FSimpleMulticastDelegate::FDelegate Delegate);
	const FTerRestCatalogEntry* FindRest(const FGuid& RestId) const;
	/** The single entry carrying Tag; nullptr before the catalog is ready, or when none or several carry it. */
	const FTerRestCatalogEntry* FindRestByTag(const FGameplayTag& Tag) const;
	const UTerRestCatalog* GetCatalog() const;

private:
	void HandleCatalogLoaded(FSoftObjectPath CatalogPath);

	UPROPERTY(Transient)
	TObjectPtr<UTerRestCatalog> LoadedCatalog;

	TSharedPtr<FStreamableHandle> LoadHandle;
	FSimpleMulticastDelegate CatalogReady;
	bool bCatalogReady = false;
};
