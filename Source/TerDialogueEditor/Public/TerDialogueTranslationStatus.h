#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationTextIndex.h"

enum class ETerDialogueTranslationStatus : uint8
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

struct TERDIALOGUEEDITOR_API FTerDialogueTranslationStatus
{
	ETerDialogueTranslationStatus State = ETerDialogueTranslationStatus::NotIndexed;
	FString Label;
	FString Translation;

	bool NeedsAttention() const
	{
		return State != ETerDialogueTranslationStatus::Native
			&& State != ETerDialogueTranslationStatus::Translated;
	}
};

/** Resolves one Dialogue line against the shared NKM Localization text index. */
class TERDIALOGUEEDITOR_API FTerDialogueTranslationStatusResolver
{
public:
	static FTerDialogueTranslationStatus Resolve(
		const FNKMLocalizationTextIndex& Index,
		FName LocalizationDomain,
		FName TextId,
		const FString& SourceText,
		const FString& Culture);
};
