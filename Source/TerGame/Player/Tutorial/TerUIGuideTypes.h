#pragma once

#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "TerUIGuideTypes.generated.h"

class ATerPlayerState;

USTRUCT(BlueprintType)
struct TERGAME_API FTerUIGuideAllowance
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide", meta=(Categories="Ter.UI.Action"))
	FGameplayTag Action;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide")
	FName TargetId;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerUIGuideStep
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide", meta=(MultiLine="true"))
	FText Text;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide")
	FVector2D TextScreenPosition = FVector2D(0.5, 0.5);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide")
	FTerUIGuideAllowance CompleteOn;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide", meta=(ToolTip="설명 단계에서만 적용"))
	bool bDimBackground = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerUIGuideRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide", meta=(Categories="Ter.UI.Screen"))
	FGameplayTag Screen;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Guide")
	TArray<FTerUIGuideStep> Steps;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerUIGuideChangedMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="UI Guide")
	TObjectPtr<ATerPlayerState> PlayerState = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="UI Guide")
	FName GuideId;

	UPROPERTY(BlueprintReadOnly, Category="UI Guide")
	int32 StepIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="UI Guide")
	bool bEnded = false;
};
