#include "World/Rest/TerRestCatalog.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

namespace TerRestTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Point_Root, "Ter.Rest.Point", "Named rest catalog entries looked up by tag (RestCatalog PointTags).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Point_CrunchClearReturn, "Ter.Rest.Point.CrunchClearReturn",
		"[임시 사양] 크런치 처치 후 이어하기 복귀 휴식처. M2 이후 콘텐츠가 생기면 제거 — Docs/AI/Claude/2026-12-09-design-crunch-clear-return-title.md");
}

const FTerRestCatalogEntry* UTerRestCatalog::FindEntry(const FGuid& RestId) const
{
	return Entries.FindByPredicate([&RestId](const FTerRestCatalogEntry& Entry)
	{
		return Entry.RestId == RestId;
	});
}

const FTerRestCatalogEntry* UTerRestCatalog::FindEntryByTag(const FGameplayTag& Tag) const
{
	if (!Tag.IsValid())
	{
		return nullptr;
	}

	const FTerRestCatalogEntry* Found = nullptr;
	for (const FTerRestCatalogEntry& Entry : Entries)
	{
		if (!Entry.PointTags.HasTagExact(Tag))
		{
			continue;
		}

		if (Found)
		{
			// Ambiguous: IsDataValid reports duplicates; never guess at runtime.
			return nullptr;
		}
		Found = &Entry;
	}

	return Found;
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
	TSet<FGameplayTag> SeenPointTags;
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

		for (const FGameplayTag& PointTag : Entry.PointTags)
		{
			if (SeenPointTags.Contains(PointTag))
			{
				Context.AddError(FText::Format(NSLOCTEXT("TerRestCatalog", "DuplicatePointTag", "Rest {0}: point tag {1} is already on another entry."),
					Id, FText::FromName(PointTag.GetTagName())));
				bHasErrors = true;
			}
			SeenPointTags.Add(PointTag);
		}
	}

	return bHasErrors ? EDataValidationResult::Invalid : EDataValidationResult::Valid;
}
#endif
