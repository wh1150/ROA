#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UObject/SoftObjectPtr.h"
#include "TerUIFontPreloadSet.generated.h"

class UFont;

/** One representative text run used to load and validate a runtime font face. */
USTRUCT(BlueprintType)
struct TERUI_API FTerUIFontWarmupEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font", meta = (AssetBundles = "Client"))
	TSoftObjectPtr<UFont> Font;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font")
	FName TypefaceFontName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font", meta = (ClampMin = "1.0", UIMin = "1.0"))
	float FontSize = 24.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Font", meta = (MultiLine = true))
	FString WarmupText = TEXT("AaZz 0123456789 가나다라마바사");
};

/**
 * Describes the runtime font faces that must be ready before a group of UI is shown.
 * Font assets remain soft references so Experiences and Game Features control residency.
 */
UCLASS(BlueprintType)
class TERUI_API UTerUIFontPreloadSet : public UDataAsset
{
	GENERATED_BODY()

public:
	const TArray<FTerUIFontWarmupEntry>& GetEntries() const { return Entries; }

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fonts", meta = (AllowPrivateAccess = "true", TitleProperty = "TypefaceFontName"))
	TArray<FTerUIFontWarmupEntry> Entries;
};
