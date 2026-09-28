#include "NKMDialogueTranslationStatus.h"

FNKMDialogueTranslationStatus FNKMDialogueTranslationStatusResolver::Resolve(
	const FNKMLocalizationTextIndex& Index,
	const FName LocalizationDomain,
	const FName TextId,
	const FString& SourceText,
	const FString& Culture)
{
	if (LocalizationDomain.IsNone() || TextId.IsNone())
	{
		return {ENKMDialogueTranslationStatus::MissingIdentity, TEXT("missing identity"), FString()};
	}

	const FNKMLocalizationIndexedText* Entry = Index.Entries.FindByPredicate(
		[LocalizationDomain, TextId](const FNKMLocalizationIndexedText& Candidate)
		{
			return Candidate.Namespace.Equals(LocalizationDomain.ToString(), ESearchCase::CaseSensitive)
				&& Candidate.Key.Equals(TextId.ToString(), ESearchCase::CaseSensitive);
		});
	if (!Entry)
	{
		return {ENKMDialogueTranslationStatus::NotIndexed, TEXT("not indexed"), FString()};
	}
	if (!Entry->SourceString.Equals(SourceText, ESearchCase::CaseSensitive))
	{
		return {ENKMDialogueTranslationStatus::Stale, TEXT("source changed"), FString()};
	}

	const FNKMLocalizationIndexedTranslation* Translation = Entry->Translations.FindByPredicate(
		[&Culture](const FNKMLocalizationIndexedTranslation& Candidate)
		{
			return Candidate.Culture.Equals(Culture, ESearchCase::CaseSensitive);
		});
	if (!Translation)
	{
		return {ENKMDialogueTranslationStatus::NotGenerated, TEXT("not generated"), FString()};
	}

	ENKMDialogueTranslationStatus State = ENKMDialogueTranslationStatus::NotGenerated;
	switch (Translation->State)
	{
	case ENKMLocalizationTranslationState::Native: State = ENKMDialogueTranslationStatus::Native; break;
	case ENKMLocalizationTranslationState::NotGenerated: State = ENKMDialogueTranslationStatus::NotGenerated; break;
	case ENKMLocalizationTranslationState::Missing: State = ENKMDialogueTranslationStatus::Missing; break;
	case ENKMLocalizationTranslationState::Translated: State = ENKMDialogueTranslationStatus::Translated; break;
	case ENKMLocalizationTranslationState::Stale: State = ENKMDialogueTranslationStatus::Stale; break;
	case ENKMLocalizationTranslationState::Invalid: State = ENKMDialogueTranslationStatus::Invalid; break;
	}
	return {State, FNKMLocalizationTextIndexBuilder::LexToString(Translation->State), Translation->Translation};
}
