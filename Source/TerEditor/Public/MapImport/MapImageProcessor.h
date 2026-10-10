// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MapImport/MapImageTypes.h"

class TEREDITOR_API FMapImageProcessor
{
public:
	static bool ProcessPng(
		const FString& FilePath,
		const FMapImageProcessOptions& Options,
		FMapImageProcessResult& OutResult,
		FString& OutError);

	static bool ProcessPixels(
		TConstArrayView<FColor> Pixels,
		FIntPoint ImageSize,
		const FMapImageProcessOptions& Options,
		FMapImageProcessResult& OutResult,
		FString& OutError);
};
