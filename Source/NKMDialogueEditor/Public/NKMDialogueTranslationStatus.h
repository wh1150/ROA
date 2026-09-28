#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationTextIndex.h"

enum class ENKMDialogueTranslationStatus : uint8
{
	MissingIdentity,
	NotIndexed,
	Native,
	NotGenerated,
	Missing,
	Translated,
	Stale,
	Invalid
};

struct NKMDIALOGUEEDITOR_API FNKMDialogueTranslationStatus
{
	ENKMDialogueTranslationStatus State = ENKMDialogueTranslationStatus::NotIndexed;
	FString Label;
	FString Translation;

	bool NeedsAttention() const
	{
		return State != ENKMDialogueTranslationStatus::Native
			&& State != ENKMDialogueTranslationStatus::Translated;
	}
};

/** Resolves one Dialogue line against the shared NKM Localization text index. */
class NKMDIALOGUEEDITOR_API FNKMDialogueTranslationStatusResolver
{
public:
	static FNKMDialogueTranslationStatus Resolve(
		const FNKMLocalizationTextIndex& Index,
		FName LocalizationDomain,
		FName TextId,
		const FString& SourceText,
		const FString& Culture);
};
