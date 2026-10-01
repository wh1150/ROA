#include "TerDialogueTranslationStatus.h"

FTerDialogueTranslationStatus FTerDialogueTranslationStatusResolver::Resolve(
	const FNKMLocalizationTextIndex& Index,
	const FName LocalizationDomain,
	const FName TextId,
	const FString& SourceText,
	const FString& Culture)
{
	if (LocalizationDomain.IsNone() || TextId.IsNone())
	{
		return {ETerDialogueTranslationStatus::MissingIdentity, TEXT("missing identity"), FString()};
	}

	const FNKMLocalizationIndexedText* Entry = Index.Entries.FindByPredicate(
		[LocalizationDomain, TextId](const FNKMLocalizationIndexedText& Candidate)
		{
			return Candidate.Namespace.Equals(LocalizationDomain.ToString(), ESearchCase::CaseSensitive)
				&& Candidate.Key.Equals(TextId.ToString(), ESearchCase::CaseSensitive);
		});
	if (!Entry)
	{
		return {ETerDialogueTranslationStatus::NotIndexed, TEXT("not indexed"), FString()};
	}
	if (!Entry->SourceString.Equals(SourceText, ESearchCase::CaseSensitive))
	{
		return {ETerDialogueTranslationStatus::Stale, TEXT("source changed"), FString()};
	}

	const FNKMLocalizationIndexedTranslation* Translation = Entry->Translations.FindByPredicate(
		[&Culture](const FNKMLocalizationIndexedTranslation& Candidate)
		{
			return Candidate.Culture.Equals(Culture, ESearchCase::CaseSensitive);
		});
	if (!Translation)
	{
		return {ETerDialogueTranslationStatus::NotGenerated, TEXT("not generated"), FString()};
	}

	ETerDialogueTranslationStatus State = ETerDialogueTranslationStatus::NotGenerated;
	switch (Translation->State)
	{
	case ENKMLocalizationTranslationState::Native: State = ETerDialogueTranslationStatus::Native; break;
	case ENKMLocalizationTranslationState::NotGenerated: State = ETerDialogueTranslationStatus::NotGenerated; break;
	case ENKMLocalizationTranslationState::Missing: State = ETerDialogueTranslationStatus::Missing; break;
	case ENKMLocalizationTranslationState::Translated: State = ETerDialogueTranslationStatus::Translated; break;
	case ENKMLocalizationTranslationState::Stale: State = ETerDialogueTranslationStatus::Stale; break;
	case ENKMLocalizationTranslationState::Invalid: State = ETerDialogueTranslationStatus::Invalid; break;
	}
	return {State, FNKMLocalizationTextIndexBuilder::LexToString(Translation->State), Translation->Translation};
}
