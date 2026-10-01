// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Engine/DataAsset.h"

#include "TerUserFacingExperienceDefinition.generated.h"

class UTexture2D;
class UUserWidget;

/** UI and local travel data for one map/Experience pair. */
UCLASS(BlueprintType)
class TERGAME_API UTerUserFacingExperienceDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** The map opened for this experience. */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = Experience, meta = (AllowedTypes = "Map"))
	FPrimaryAssetId MapID;

	/** The gameplay Experience supplied to the destination GameMode in the travel URL. */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = Experience, meta = (AllowedTypes = "TerExperienceDefinition"))
	FPrimaryAssetId ExperienceID;

	/** Additional URL options supplied when opening this experience. */
	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = Experience)
	TMap<FString, FString> ExtraArgs;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = Experience)
	FText TileTitle;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = Experience)
	FText TileSubTitle;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = Experience)
	FText TileDescription;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = Experience)
	TObjectPtr<UTexture2D> TileIcon;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = LoadingScreen)
	TSoftClassPtr<UUserWidget> LoadingScreenWidget;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = Experience)
	bool bIsDefaultExperience = false;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = Experience)
	bool bShowInFrontEnd = true;

};
