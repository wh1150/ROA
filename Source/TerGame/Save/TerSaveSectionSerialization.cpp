// Copyright Epic Games, Inc. All Rights Reserved.

#include "Save/TerSaveSectionSerialization.h"

#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Class.h"

bool FTerSaveSectionSerialization::StructToJson(const UScriptStruct* StructType, const void* StructData, FString& OutJson, FString& OutError)
{
	if (!StructType || !StructData)
	{
		OutError = TEXT("A valid USTRUCT type and data are required for save serialization.");
		return false;
	}

	if (!FJsonObjectConverter::UStructToJsonObjectString(StructType, StructData, OutJson, 0, 0, 0, nullptr, false))
	{
		OutError = FString::Printf(TEXT("Could not serialize %s to JSON."), *StructType->GetName());
		return false;
	}

	return true;
}

bool FTerSaveSectionSerialization::JsonToStruct(const FString& Json, const UScriptStruct* StructType, void* OutStructData, FString& OutError)
{
	if (!StructType || !OutStructData)
	{
		OutError = TEXT("A valid USTRUCT type and destination are required for save deserialization.");
		return false;
	}

	TSharedPtr<FJsonObject> JsonObject;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, JsonObject) || !JsonObject.IsValid())
	{
		OutError = TEXT("The section data is not a valid JSON object.");
		return false;
	}

	FText FailureReason;
	if (!FJsonObjectConverter::JsonObjectToUStruct(
		JsonObject.ToSharedRef(), StructType, OutStructData, 0, 0, true, &FailureReason))
	{
		OutError = FailureReason.IsEmpty()
			? FString::Printf(TEXT("Could not deserialize JSON into %s."), *StructType->GetName())
			: FailureReason.ToString();
		return false;
	}

	return true;
}
