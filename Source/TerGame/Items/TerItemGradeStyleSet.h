#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Items/TerItemGrade.h"
#include "TerItemGradeStyleSet.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerItemGradeStyle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Item Grade")
	FText DisplayName;

	UPROPERTY(EditAnywhere, Category="Item Grade")
	FLinearColor Color = FLinearColor::White;
};

UCLASS()
class TERGAME_API UTerItemGradeStyleSet : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category="Item Grade")
	TMap<ETerItemGrade, FTerItemGradeStyle> Styles;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
