#include "NKMTextRef.h"

#include "Internationalization/Text.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/StringTableRegistry.h"
#include "Internationalization/StringTableCore.h"
#include "NKMLocalizationSettings.h"
#include "UObject/PropertyPortFlags.h"
#include "UObject/UnrealType.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(NKMTextRef)

namespace
{
	ETextGender ToTextGender(const ENKMTextGender Gender)
	{
		switch (Gender)
		{
		case ENKMTextGender::Masculine:
			return ETextGender::Masculine;
		case ENKMTextGender::Feminine:
			return ETextGender::Feminine;
		default:
			return ETextGender::Neuter;
		}
	}

	FFormatNamedArguments MakeFormatArguments(const TArray<FNKMTextFormatArgument>& Arguments)
	{
		FFormatNamedArguments Result;
		for (const FNKMTextFormatArgument& Argument : Arguments)
		{
			if (Argument.ArgumentName.IsEmpty())
			{
				continue;
			}

			switch (Argument.ArgumentType)
			{
			case ENKMTextFormatArgumentType::Text:
				Result.Add(Argument.ArgumentName, Argument.TextValue);
				break;
			case ENKMTextFormatArgumentType::Integer:
				Result.Add(Argument.ArgumentName, Argument.IntegerValue);
				break;
			case ENKMTextFormatArgumentType::Number:
				Result.Add(Argument.ArgumentName, Argument.NumberValue);
				break;
			case ENKMTextFormatArgumentType::Gender:
				Result.Add(Argument.ArgumentName, ToTextGender(Argument.GenderValue));
				break;
			default:
				break;
			}
		}
		return Result;
	}

	bool IsValidAlias(const FString& Alias)
	{
		if (!GetDefault<UNKMLocalizationSettings>()->IsAllowedTableId(Alias))
		{
			return false;
		}
		for (const TCHAR Character : Alias)
		{
			if (!FChar::IsAlnum(Character) && Character != TEXT('_') && Character != TEXT('.'))
			{
				return false;
			}
		}
		return true;
	}

	void VisitModifiers(const FString& Pattern, TFunctionRef<void(const FString&, ENKMTextFormatArgumentType)> Visit)
	{
		for (int32 Index = 0; Index < Pattern.Len(); ++Index)
		{
			if (Pattern[Index] == TEXT('`')) { ++Index; continue; }
			if (Pattern[Index] != TEXT('{')) { continue; }
			int32 End = Index + 1;
			while (End < Pattern.Len() && Pattern[End] != TEXT('}') && Pattern[End] != TEXT('{')) { ++End; }
			if (End == Pattern.Len() || Pattern[End] != TEXT('}')) { continue; }
			const FString Name = Pattern.Mid(Index + 1, End - Index - 1);
			const FString Suffix = Pattern.Mid(End + 1);
			if (Suffix.StartsWith(TEXT("|plural("), ESearchCase::CaseSensitive) || Suffix.StartsWith(TEXT("|ordinal("), ESearchCase::CaseSensitive)) { Visit(Name, ENKMTextFormatArgumentType::Number); }
			else if (Suffix.StartsWith(TEXT("|gender("), ESearchCase::CaseSensitive)) { Visit(Name, ENKMTextFormatArgumentType::Gender); }
			else if (Suffix.StartsWith(TEXT("|hpp("), ESearchCase::CaseSensitive)) { Visit(Name, ENKMTextFormatArgumentType::Text); }
		}
	}
}

void FNKMTextFormatValidator::InferArgumentTypes(const FString& Pattern, FNKMTextArgumentTypes& Types)
{
	VisitModifiers(Pattern, [&Types](const FString& Name, const ENKMTextFormatArgumentType Type) { Types.FindOrAdd(Name) = Type; });
}

FString FNKMTextFormatValidator::WriteArgumentTypes(const FNKMTextArgumentTypes& Types)
{
	// Array entries preserve case-sensitive names even though String Table metadata keys are FName.
	TArray<TSharedPtr<FJsonValue>> Arguments;
	TArray<FString> Names;
	for (const auto& Pair : Types) { Names.Add(Pair.Key); }
	Names.Sort(FLocKeySortedMapLess());
	for (const FString& Name : Names)
	{
		auto Argument = MakeShared<FJsonObject>();
		Argument->SetStringField(TEXT("name"), Name);
		Argument->SetNumberField(TEXT("type"), static_cast<int32>(Types.FindChecked(Name)));
		Arguments.Add(MakeShared<FJsonValueObject>(Argument));
	}
	FString Json;
	FJsonSerializer::Serialize(Arguments, TJsonWriterFactory<>::Create(&Json));
	return Json;
}

bool FNKMTextFormatValidator::ReadArgumentTypes(const TMap<FName, FString>& Metadata, FNKMTextArgumentTypes& Types, TArray<FString>& Errors)
{
	const FString* Json = Metadata.Find(TEXT("FormatArgumentTypes"));
	if (!Json) { return Errors.IsEmpty(); }
	TArray<TSharedPtr<FJsonValue>> Arguments;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(*Json), Arguments))
	{ Errors.Add(TEXT("Invalid FormatArgumentTypes metadata.")); return false; }
	for (const auto& Value : Arguments)
	{
		const TSharedPtr<FJsonObject> Argument = Value.IsValid() && Value->Type == EJson::Object ? Value->AsObject() : nullptr;
		FString Name;
		double Type = -1;
		if (!Argument.IsValid() || !Argument->TryGetStringField(TEXT("name"), Name) || Name.IsEmpty()
			|| !Argument->TryGetNumberField(TEXT("type"), Type) || Type < 0 || Type > static_cast<int32>(ENKMTextFormatArgumentType::Gender) || Type != static_cast<int32>(Type))
		{ Errors.Add(TEXT("Invalid argument type metadata.")); continue; }
		Types.Add(Name, static_cast<ENKMTextFormatArgumentType>(static_cast<int32>(Type)));
	}
	return Errors.IsEmpty();
}

bool FNKMTextFormatValidator::Validate(const FString& Pattern, const FString& Culture,
	const FNKMTextArgumentTypes& Types, TArray<FString>& Errors, TArray<FString>& Warnings)
{
	const FTextFormat Format = FTextFormat::FromString(Pattern);
	if (!Format.IsValid()) { Errors.Add(TEXT("Invalid FText format pattern.")); return false; }
	const FCulturePtr ResolvedCulture = FInternationalization::Get().GetCulture(Culture);
	if (!ResolvedCulture.IsValid()) { Errors.Add(TEXT("Unknown culture: ") + Culture); return false; }
	TArray<FString> CultureErrors;
	Format.ValidatePattern(ResolvedCulture, CultureErrors);
	for (const FString& Error : CultureErrors)
	{
		// Engine marks redundant/unused forms invalid although they cannot select a missing branch.
		if (Error.Contains(TEXT("is redundant")) || Error.Contains(TEXT("an unused plural form"))) { Warnings.Add(Error); }
		else { Errors.Add(Error); }
	}
	VisitModifiers(Pattern, [&Types, &Errors](const FString& Name, const ENKMTextFormatArgumentType Required)
	{
		for (const auto& Pair : Types)
		{
			if (!Pair.Key.Equals(Name, ESearchCase::CaseSensitive)) { continue; }
			const bool bNumeric = Required == ENKMTextFormatArgumentType::Number && Pair.Value == ENKMTextFormatArgumentType::Integer;
			if (Pair.Value != Required && !bNumeric) { Errors.Add(TEXT("Argument '") + Name + TEXT("' has an incompatible type for its format modifier.")); }
			break;
		}
	});
	return Errors.IsEmpty();
}

FString FNKMTextRef::ToString() const
{
	return IsSet() ? FString::Printf(TEXT("%s::%s"), *TableId.ToString(), *Key) : FString();
}

FText FNKMTextRef::Resolve() const
{
	FText Text;
	TryResolve(Text);
	return Text;
}

bool FNKMTextRef::TryResolve(FText& OutText) const
{
	OutText = FText::GetEmpty();
	FName RuntimeTableId;
	if (!IsSet() || !ResolveTableId(TableId, RuntimeTableId))
	{
		return false;
	}
	// String Tables are preloaded by UNKMLocalizationSubsystem. Gameplay resolution
	// must never introduce a blocking asset load.
	const FStringTableConstPtr Table = FStringTableRegistry::Get().FindStringTable(RuntimeTableId);
	FString Source;
	if (!Table.IsValid() || !Table->GetSourceString(Key, Source)) { return false; }
	OutText = FText::FromStringTable(RuntimeTableId, Key, EStringTableLoadingPolicy::Find);
	return true;
}

bool FNKMTextRef::Parse(const FString& Value, const FName DefaultTableId, FNKMTextRef& OutRef, FString* OutError)
{
	const FString CleanValue = Value.TrimStartAndEnd();
	FString TableString;
	FString KeyString;
	if (!CleanValue.Split(TEXT("::"), &TableString, &KeyString, ESearchCase::CaseSensitive, ESearchDir::FromStart))
	{
		TableString = DefaultTableId.ToString();
		KeyString = CleanValue;
	}

	TableString.TrimStartAndEndInline();
	KeyString.TrimStartAndEndInline();
	if (TableString.IsEmpty() || KeyString.IsEmpty() || KeyString.Contains(TEXT("::")))
	{
		if (OutError)
		{
			*OutError = TEXT("Text reference must be 'Table.Alias::Key', or 'Key' with a default table.");
		}
		return false;
	}

	const FName ParsedTable(*TableString);
	FName RuntimeTableId;
	if (!ResolveTableId(ParsedTable, RuntimeTableId))
	{
		if (OutError)
		{
			*OutError = FString::Printf(TEXT("Unknown or invalid String Table alias '%s'."), *TableString);
		}
		return false;
	}

	OutRef = FNKMTextRef(ParsedTable, MoveTemp(KeyString));
	return true;
}

bool FNKMTextRef::ResolveTableId(const FName AliasOrObjectPath, FName& OutRuntimeTableId)
{
	if (AliasOrObjectPath.IsNone())
	{
		return false;
	}

	const FString Value = AliasOrObjectPath.ToString();
	if (Value.StartsWith(TEXT("/Game/"), ESearchCase::CaseSensitive) && Value.Contains(TEXT(".")))
	{
		OutRuntimeTableId = AliasOrObjectPath;
		return true;
	}

	if (GetDefault<UNKMLocalizationSettings>()->TryResolveOverride(AliasOrObjectPath, OutRuntimeTableId))
	{
		return true;
	}

	if (!IsValidAlias(Value))
	{
		return false;
	}

	OutRuntimeTableId = FName(*GetDefault<UNKMLocalizationSettings>()->MakeConventionalTableObjectPath(AliasOrObjectPath));
	return true;
}

bool FNKMTextRef::ExportTextItem(
	FString& ValueStr,
	const FNKMTextRef& DefaultValue,
	UObject* Parent,
	const int32 PortFlags,
	UObject* ExportRootScope) const
{
	const FString Exported = ToString();
	ValueStr += (PortFlags & PPF_Delimited)
		? FString::Printf(TEXT("\"%s\""), *Exported.ReplaceCharWithEscapedChar())
		: Exported;
	return true;
}

bool FNKMTextRef::ImportTextItem(const TCHAR*& Buffer, const int32 PortFlags, UObject* Parent, FOutputDevice* ErrorText)
{
	// An unset ref exports as "", and Blueprint compiles an empty struct literal as "()": both import as unset.
	if (FCString::Strncmp(Buffer, TEXT("()"), 2) == 0)
	{
		*this = FNKMTextRef();
		Buffer += 2;
		return true;
	}

	FString Imported;
	const TCHAR* NewBuffer = FPropertyHelpers::ReadToken(Buffer, Imported, true);
	if (!NewBuffer)
	{
		return false;
	}

	if (Imported.TrimStartAndEnd().IsEmpty())
	{
		*this = FNKMTextRef();
		Buffer = NewBuffer;
		return true;
	}

	FNKMTextRef Parsed;
	FString Error;
	if (!Parse(Imported, NAME_None, Parsed, &Error))
	{
		if (ErrorText)
		{
			ErrorText->Logf(TEXT("FNKMTextRef: %s"), *Error);
		}
		return false;
	}

	*this = MoveTemp(Parsed);
	Buffer = NewBuffer;
	return true;
}

FText UNKMLocalizationTextLibrary::ResolveTextReference(const FNKMTextRef& TextReference)
{
	return TextReference.Resolve();
}

FText UNKMLocalizationTextLibrary::FormatTextReference(
	const FNKMTextRef& TextReference,
	const TArray<FNKMTextFormatArgument>& Arguments)
{
	return FormatText(TextReference.Resolve(), Arguments);
}

FText UNKMLocalizationTextLibrary::FormatText(
	const FText& Pattern,
	const TArray<FNKMTextFormatArgument>& Arguments)
{
	return FText::Format(Pattern, MakeFormatArguments(Arguments));
}

FNKMTextFormatArgument UNKMLocalizationTextLibrary::MakeTextArgument(
	const FString& ArgumentName,
	const FText& Value)
{
	FNKMTextFormatArgument Argument;
	Argument.ArgumentName = ArgumentName;
	Argument.ArgumentType = ENKMTextFormatArgumentType::Text;
	Argument.TextValue = Value;
	return Argument;
}

FNKMTextFormatArgument UNKMLocalizationTextLibrary::MakeIntegerArgument(
	const FString& ArgumentName,
	const int64 Value)
{
	FNKMTextFormatArgument Argument;
	Argument.ArgumentName = ArgumentName;
	Argument.ArgumentType = ENKMTextFormatArgumentType::Integer;
	Argument.IntegerValue = Value;
	return Argument;
}

FNKMTextFormatArgument UNKMLocalizationTextLibrary::MakeNumberArgument(
	const FString& ArgumentName,
	const double Value)
{
	FNKMTextFormatArgument Argument;
	Argument.ArgumentName = ArgumentName;
	Argument.ArgumentType = ENKMTextFormatArgumentType::Number;
	Argument.NumberValue = Value;
	return Argument;
}

FNKMTextFormatArgument UNKMLocalizationTextLibrary::MakeGenderArgument(
	const FString& ArgumentName,
	const ENKMTextGender Value)
{
	FNKMTextFormatArgument Argument;
	Argument.ArgumentName = ArgumentName;
	Argument.ArgumentType = ENKMTextFormatArgumentType::Gender;
	Argument.GenderValue = Value;
	return Argument;
}

bool UNKMLocalizationTextLibrary::ParseTextReference(
	const FString& Value,
	const FName DefaultTableId,
	FNKMTextRef& OutReference)
{
	return FNKMTextRef::Parse(Value, DefaultTableId, OutReference);
}

bool UNKMLocalizationTextLibrary::MakeBoundTextReference(
	const FName BindingProfile,
	const FName RecordId,
	const FName FieldName,
	FNKMTextRef& OutReference)
{
	return GetDefault<UNKMLocalizationSettings>()->TryMakeTextReference(
		BindingProfile,
		RecordId,
		FieldName,
		OutReference);
}

FText UNKMLocalizationTextLibrary::ResolveBoundText(
	const FName BindingProfile,
	const FName RecordId,
	const FName FieldName)
{
	return GetDefault<UNKMLocalizationSettings>()->ResolveBoundText(
		BindingProfile,
		RecordId,
		FieldName);
}

bool UNKMLocalizationTextLibrary::TryResolveBoundText(const FName BindingProfile, const FName RecordId,
	const FName FieldName, FText& OutText)
{
	OutText = FText::GetEmpty();
	FNKMTextRef Reference;
	FName RuntimeTableId;
	if (!GetDefault<UNKMLocalizationSettings>()->TryMakeTextReference(BindingProfile, RecordId, FieldName, Reference)
		|| !FNKMTextRef::ResolveTableId(Reference.TableId, RuntimeTableId)) { return false; }
	const auto Table = FStringTableRegistry::Get().FindStringTable(RuntimeTableId);
	FString Source;
	if (!Table.IsValid() || !Table->GetSourceString(Reference.Key, Source) || Source.TrimStartAndEnd().IsEmpty()) { return false; }
	OutText = Reference.Resolve();
	return true;
}
