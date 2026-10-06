// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UScriptStruct;

/** JSON conversion helpers for typed save section USTRUCT payloads. */
class TERGAME_API FTerSaveSectionSerialization
{
public:
	static bool StructToJson(const UScriptStruct* StructType, const void* StructData, FString& OutJson, FString& OutError);
	static bool JsonToStruct(const FString& Json, const UScriptStruct* StructType, void* OutStructData, FString& OutError);
};
