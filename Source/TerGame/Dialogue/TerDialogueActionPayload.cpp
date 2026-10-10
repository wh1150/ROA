#include "Dialogue/TerDialogueActionPayload.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "UObject/UnrealType.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialogueActionPayload)

namespace TerDialogueActionPayload
{
	static bool Fail(FText& Error, const FString& Reason) { Error = FText::FromString(Reason); return false; }
	static bool Supported(FProperty* Property)
	{
		if (Property->ArrayDim != 1) { return false; }
		if (auto* Struct = CastField<FStructProperty>(Property))
		{
			// Dynamic type containers can hide hard references or accept arbitrary JSON struct types.
			if (Struct->Struct == FInstancedStruct::StaticStruct() || Struct->Struct->GetFName() == TEXT("InstancedPropertyBag")) { return false; }
			for (TFieldIterator<FProperty> It(Struct->Struct); It; ++It) { if (!Supported(*It)) { return false; } }
			return true;
		}
		return CastField<FBoolProperty>(Property) || CastField<FNumericProperty>(Property) || CastField<FEnumProperty>(Property)
			|| CastField<FNameProperty>(Property) || CastField<FStrProperty>(Property) || CastField<FSoftObjectProperty>(Property);
	}
	static bool Finite(FProperty* Property, const void* Value)
	{
		if (auto* Enum = CastField<FEnumProperty>(Property))
		{ return Enum->GetEnum()->GetIndexByValue(Enum->GetUnderlyingProperty()->GetSignedIntPropertyValue(Value)) != INDEX_NONE; }
		if (auto* Byte = CastField<FByteProperty>(Property); Byte && Byte->Enum)
		{ return Byte->Enum->GetIndexByValue(Byte->GetPropertyValue(Value)) != INDEX_NONE; }
		if (auto* Numeric = CastField<FNumericProperty>(Property); Numeric && Numeric->IsFloatingPoint())
		{ return FMath::IsFinite(Numeric->GetFloatingPointPropertyValue(Value)); }
		if (auto* Struct = CastField<FStructProperty>(Property))
		{ for (TFieldIterator<FProperty> It(Struct->Struct); It; ++It) { if (!Finite(*It, It->ContainerPtrToValuePtr<void>(Value))) { return false; } } }
		return true;
	}
	static bool CheckSchema(FGameplayTag Tag, int32 Version, const FInstancedStruct& Payload, FText& Error)
	{
		const auto* Schema = GetDefault<UTerDialogueSettings>()->FindActionSchema(Tag);
		if (!Tag.IsValid() || !Schema || !Schema->DefaultPayload.IsValid() || Version < 1 || Schema->Version != Version
			|| !Payload.IsValid() || Payload.GetScriptStruct() != Schema->DefaultPayload.GetScriptStruct())
		{ return Fail(Error, TEXT("Action payload requires one registered tag, matching schema version and USTRUCT type.")); }
		return ValidateValue(Payload, Error);
	}
	bool ValidateValue(const FInstancedStruct& Payload, FText& Error)
	{
		if (!Payload.IsValid()) { return Fail(Error, TEXT("Missing typed payload.")); }
		for (TFieldIterator<FProperty> It(Payload.GetScriptStruct()); It; ++It)
		{
			if (!Supported(*It) || !Finite(*It, It->ContainerPtrToValuePtr<void>(Payload.GetMemory())))
			{ return Fail(Error, FString::Printf(TEXT("Unsupported or non-finite payload field '%s'. Use scalar, enum, value struct or soft asset fields, not hard objects/containers/FText."), *It->GetName())); }
		}
		return true;
	}
	bool Validate(FGameplayTag Tag, int32 Version, const FInstancedStruct& Payload, FText& Error)
	{ return CheckSchema(Tag, Version, Payload, Error); }
	bool Export(FGameplayTag Tag, int32 Version, const FInstancedStruct& Payload, TSharedPtr<FJsonObject>& OutJson, FText& Error)
	{
		OutJson.Reset();
		if (!CheckSchema(Tag, Version, Payload, Error)) { return false; }
		auto Json = MakeShared<FJsonObject>();
		for (TFieldIterator<FProperty> It(Payload.GetScriptStruct()); It; ++It)
		{
			if (!It->HasAnyPropertyFlags(CPF_Edit) || It->HasAnyPropertyFlags(CPF_Transient)) { continue; }
			const auto Value = FJsonObjectConverter::UPropertyToJsonValue(*It, It->ContainerPtrToValuePtr<void>(Payload.GetMemory()));
			if (!Value.IsValid()) { return Fail(Error, TEXT("Could not serialize action payload field.")); }
			Json->SetField(It->GetName(), Value); // Exact reflection identifier, never a display label or camel-case guess.
		}
		OutJson = Json; return true;
	}
	bool Import(FGameplayTag Tag, int32 Version, const TSharedPtr<FJsonObject>& Json, FInstancedStruct& OutPayload, FText& Error)
	{
		OutPayload.Reset();
		const auto* Schema = GetDefault<UTerDialogueSettings>()->FindActionSchema(Tag);
		if (!Schema || !Json.IsValid()) { return Fail(Error, TEXT("Typed Action requires a registered, unambiguous schema and a payload object.")); }
		if (!CheckSchema(Tag, Version, Schema->DefaultPayload, Error)) { return false; }
		FInstancedStruct Candidate = Schema->DefaultPayload;
		for (const auto& Pair : Json->Values)
		{
			const FString FieldName(*Pair.Key);
			FProperty* Property = nullptr;
			for (TFieldIterator<FProperty> It(Candidate.GetScriptStruct()); It; ++It)
			{ if (It->GetName().Equals(FieldName, ESearchCase::CaseSensitive)) { Property = *It; break; } }
			if (!Property || !Property->HasAnyPropertyFlags(CPF_Edit) || Property->HasAnyPropertyFlags(CPF_Transient)
				|| !Pair.Value.IsValid() || Pair.Value->Type == EJson::Null)
			{ return Fail(Error, FString::Printf(TEXT("Unknown, non-editable or null payload field '%s'."), *Pair.Key)); }
			if (CastField<FBoolProperty>(Property) && Pair.Value->Type != EJson::Boolean)
			{ return Fail(Error, TEXT("Payload bool fields require JSON booleans.")); }
			if (auto* Numeric = CastField<FNumericProperty>(Property); Numeric && !Numeric->IsEnum())
			{
				double Number = 0;
				if (Pair.Value->Type != EJson::Number || !Pair.Value->TryGetNumber(Number) || !FMath::IsFinite(Number)
					|| (Numeric->IsInteger() && (FMath::FloorToDouble(Number) != Number || FMath::Abs(Number) > 9007199254740991.0)))
				{ return Fail(Error, TEXT("Numeric payload fields require finite JSON numbers; integers must be exact.")); }
				if (Numeric->IsInteger())
				{
					const bool Unsigned = CastField<FUInt64Property>(Numeric) || CastField<FUInt32Property>(Numeric) || CastField<FUInt16Property>(Numeric) || CastField<FByteProperty>(Numeric);
					const double Limit = FMath::Pow(2.0, Numeric->GetElementSize() * 8 - (Unsigned ? 0 : 1));
					if (Number < (Unsigned ? 0.0 : -Limit) || Number >= Limit) { return Fail(Error, TEXT("Payload integer is outside its C++ type range.")); }
				}
			}
			if ((CastField<FNameProperty>(Property) || CastField<FStrProperty>(Property) || CastField<FSoftObjectProperty>(Property)) && Pair.Value->Type != EJson::String)
			{ return Fail(Error, TEXT("Name, string and soft asset payload fields require JSON strings.")); }
			UEnum* Enum = nullptr;
			if (auto* EnumProperty = CastField<FEnumProperty>(Property)) { Enum = EnumProperty->GetEnum(); }
			else if (auto* Byte = CastField<FByteProperty>(Property)) { Enum = Byte->Enum; }
			if (Enum && (Pair.Value->Type != EJson::String || Enum->GetValueByNameString(Pair.Value->AsString()) == INDEX_NONE))
			{ return Fail(Error, TEXT("Enum payload fields require a declared enumerator name.")); }
			if (!FJsonObjectConverter::JsonValueToUProperty(Pair.Value, Property, Property->ContainerPtrToValuePtr<void>(Candidate.GetMutableMemory()), 0, 0, true, &Error))
			{ return false; }
		}
		if (!CheckSchema(Tag, Version, Candidate, Error)) { return false; }
		OutPayload = MoveTemp(Candidate); return true;
	}
}
