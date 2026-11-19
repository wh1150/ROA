#include "World/Rest/TerRestCatalog.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

const FTerRestCatalogEntry* UTerRestCatalog::FindEntry(const FGuid& RestId) const
{
	return Entries.FindByPredicate([&RestId](const FTerRestCatalogEntry& Entry)
	{
		return Entry.RestId == RestId;
	});
}

const FTerRestRegionInfo* UTerRestCatalog::FindRegion(const FGameplayTag& Region) const
{
	return Regions.FindByPredicate([&Region](const FTerRestRegionInfo& Info)
	{
		return Info.Region == Region;
	});
}

#if WITH_EDITOR
EDataValidationResult UTerRestCatalog::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult SuperResult = Super::IsDataValid(Context);
	bool bHasErrors = SuperResult == EDataValidationResult::Invalid;
	TSet<FGuid> SeenIds;
	TSet<FGameplayTag> SeenRegions;
	for (const FTerRestRegionInfo& Info : Regions)
	{
		if (SeenRegions.Contains(Info.Region))
		{
			Context.AddWarning(FText::Format(NSLOCTEXT("TerRestCatalog", "DuplicateRegion", "Duplicate region: {0}"), FText::FromName(Info.Region.GetTagName())));
		}
		SeenRegions.Add(Info.Region);
	}

	for (const FTerRestCatalogEntry& Entry : Entries)
	{
		const FText Id = FText::FromString(Entry.RestId.ToString());
		if (SeenIds.Contains(Entry.RestId))
		{
			Context.AddError(FText::Format(NSLOCTEXT("TerRestCatalog", "DuplicateId", "Duplicate rest GUID: {0}"), Id));
			bHasErrors = true;
		}
		SeenIds.Add(Entry.RestId);

		if (Entry.DisplayName.IsEmpty() || !Entry.Region.IsValid())
		{
			Context.AddWarning(FText::Format(NSLOCTEXT("TerRestCatalog", "MissingAuthoring", "Rest {0}: display name or region is empty."), Id));
		}
		if (Entry.Region.IsValid() && !SeenRegions.Contains(Entry.Region))
		{
			Context.AddWarning(FText::Format(NSLOCTEXT("TerRestCatalog", "UnknownRegion", "Rest {0}: region is absent from Regions."), Id));
		}
		if (Entry.bMissingFromSource)
		{
			Context.AddWarning(FText::Format(NSLOCTEXT("TerRestCatalog", "MissingSource", "Rest {0}: missing from source. Regenerate or explicitly clean up."), Id));
		}
	}

	return bHasErrors ? EDataValidationResult::Invalid : EDataValidationResult::Valid;
}
#endif
