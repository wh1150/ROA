#include "UI/Fonts/TerUIFontPreloadSet.h"

#include "Engine/Font.h"
#include "Misc/DataValidation.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerUIFontPreloadSet)

#if WITH_EDITOR
EDataValidationResult UTerUIFontPreloadSet::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	if (Entries.IsEmpty())
	{
		Context.AddError(NSLOCTEXT("TerUI", "EmptyFontPreloadSet", "A font preload set requires at least one warmup entry."));
		return EDataValidationResult::Invalid;
	}

	TSet<FString> SeenEntries;
	for (const FTerUIFontWarmupEntry& Entry : Entries)
	{
		if (Entry.Font.IsNull())
		{
			Context.AddError(NSLOCTEXT("TerUI", "MissingWarmupFont", "Every font warmup entry requires a Font asset."));
			Result = EDataValidationResult::Invalid;
		}
		if (Entry.TypefaceFontName.IsNone())
		{
			Context.AddError(NSLOCTEXT("TerUI", "MissingWarmupTypeface", "Every font warmup entry requires a Typeface Font Name."));
			Result = EDataValidationResult::Invalid;
		}
		if (Entry.FontSize <= 0.0f)
		{
			Context.AddError(NSLOCTEXT("TerUI", "InvalidWarmupFontSize", "Every font warmup entry requires a positive Font Size."));
			Result = EDataValidationResult::Invalid;
		}
		if (Entry.WarmupText.IsEmpty())
		{
			Context.AddError(NSLOCTEXT("TerUI", "MissingWarmupText", "Every font warmup entry requires representative Warmup Text."));
			Result = EDataValidationResult::Invalid;
		}

		const FString Key = FString::Printf(TEXT("%s|%s|%g"),
			*Entry.Font.ToSoftObjectPath().ToString(), *Entry.TypefaceFontName.ToString(), Entry.FontSize);
		if (SeenEntries.Contains(Key))
		{
			Context.AddWarning(FText::Format(
				NSLOCTEXT("TerUI", "DuplicateFontWarmup", "Duplicate font warmup entry: {0}"),
				FText::FromString(Key)));
		}
		SeenEntries.Add(Key);
	}

	return Result;
}
#endif
