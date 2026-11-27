#pragma once

#include "CoreMinimal.h"
#include "Items/TerItemGrade.h"
#include "UObject/SoftObjectPtr.h"
#include "TerAcquisitionBannerTypes.generated.h"

class UTexture2D;

UENUM(BlueprintType)
enum class ETerAcquisitionBannerKind : uint8
{
	Major,
	Minor
};

UENUM(BlueprintType)
enum class ETerAcquisitionBannerOverride : uint8
{
	UseCategoryRule,
	Major,
	Minor
};

/** One acquired item (or the NUX gain) as a banner shows it. Quantity 0 means "nothing to show". */
USTRUCT(BlueprintType)
struct TERGAME_API FTerAcquisitionBannerEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Acquisition Banner")
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly, Category="Acquisition Banner")
	FText Description;

	UPROPERTY(BlueprintReadOnly, Category="Acquisition Banner")
	ETerItemGrade Grade = ETerItemGrade::Common;

	UPROPERTY(BlueprintReadOnly, Category="Acquisition Banner")
	FText GradeName;

	UPROPERTY(BlueprintReadOnly, Category="Acquisition Banner")
	FLinearColor GradeColor = FLinearColor::White;

	/** Loaded asynchronously by the widget; null hides the icon. */
	UPROPERTY(BlueprintReadOnly, Category="Acquisition Banner")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(BlueprintReadOnly, Category="Acquisition Banner")
	int32 Quantity = 0;

	/** Increasing per banner line so widgets can tell new lines from ones already on screen. 0 = unassigned. */
	int32 Serial = 0;

	bool IsSet() const { return Quantity > 0; }
};
