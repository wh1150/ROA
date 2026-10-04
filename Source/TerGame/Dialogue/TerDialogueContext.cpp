#include "Dialogue/TerDialogueContext.h"

#include "Dialogue/TerDialogueSettings.h"

#include "Internationalization/Text.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/Culture.h"
#include "Internationalization/LocKeyFuncs.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialogueContext)

#define LOCTEXT_NAMESPACE "TerDialogueContext"

namespace
{
	FNKMTextFormatArgument MakeStoredValue(const ENKMTextFormatArgumentType Type)
	{
		FNKMTextFormatArgument Result;
		Result.ArgumentType = Type;
		return Result;
	}

	void AddDiagnostic(
		TArray<FTerDialogueDiagnostic>& Diagnostics,
		const FString& ArgumentName,
		const FText& Message)
	{
		FTerDialogueDiagnostic& Diagnostic = Diagnostics.AddDefaulted_GetRef();
		Diagnostic.ArgumentName = ArgumentName;
		Diagnostic.Message = Message;
	}
}

void UTerDialogueValueMapProvider::GetDialogueValueDescriptors_Implementation(
	TArray<FTerDialogueProvidedValueDescriptor>& OutValues) const
{
	OutValues = DeclaredValues;
}

void UTerDialogueValueMapProvider::SetText(const FName ValueKey, const FText Value)
{
	FNKMTextFormatArgument& Stored = Values.FindOrAdd(ValueKey, MakeStoredValue(ENKMTextFormatArgumentType::Text));
	Stored.ArgumentType = ENKMTextFormatArgumentType::Text;
	Stored.TextValue = Value;
}

void UTerDialogueValueMapProvider::SetInteger(const FName ValueKey, const int64 Value)
{
	FNKMTextFormatArgument& Stored = Values.FindOrAdd(ValueKey, MakeStoredValue(ENKMTextFormatArgumentType::Integer));
	Stored.ArgumentType = ENKMTextFormatArgumentType::Integer;
	Stored.IntegerValue = Value;
}

void UTerDialogueValueMapProvider::SetNumber(const FName ValueKey, const double Value)
{
	FNKMTextFormatArgument& Stored = Values.FindOrAdd(ValueKey, MakeStoredValue(ENKMTextFormatArgumentType::Number));
	Stored.ArgumentType = ENKMTextFormatArgumentType::Number;
	Stored.NumberValue = Value;
}

void UTerDialogueValueMapProvider::SetGender(const FName ValueKey, const ENKMTextGender Value)
{
	FNKMTextFormatArgument& Stored = Values.FindOrAdd(ValueKey, MakeStoredValue(ENKMTextFormatArgumentType::Gender));
	Stored.ArgumentType = ENKMTextFormatArgumentType::Gender;
	Stored.GenderValue = Value;
}

bool UTerDialogueValueMapProvider::RemoveValue(const FName ValueKey)
{
	return Values.Remove(ValueKey) > 0;
}

ETerDialogueResolveResult UTerDialogueValueMapProvider::ResolveDialogueArgument_Implementation(
	const FName ValueKey,
	const ENKMTextFormatArgumentType ExpectedType,
	FNKMTextFormatArgument& OutValue,
	FText& OutError) const
{
	const FNKMTextFormatArgument* Stored = Values.Find(ValueKey);
	if (!Stored)
	{
		OutError = FText::Format(LOCTEXT("ValueNotFound", "Value '{0}' was not found."), FText::FromName(ValueKey));
		return ETerDialogueResolveResult::NotFound;
	}
	if (Stored->ArgumentType != ExpectedType)
	{
		OutError = FText::Format(LOCTEXT("ValueTypeMismatch", "Value '{0}' has the wrong type."), FText::FromName(ValueKey));
		return ETerDialogueResolveResult::TypeMismatch;
	}
	OutValue = *Stored;
	return ETerDialogueResolveResult::Succeeded;
}

bool UTerDialogueContext::RegisterProvider(const FName ProviderId, UObject* Provider)
{
	if (ProviderId.IsNone() || !IsValid(Provider)
		|| !Provider->GetClass()->ImplementsInterface(UTerDialogueContextProvider::StaticClass()))
	{
		return false;
	}
	if (!GetDefault<UTerDialogueSettings>()->IsProviderInstanceCompatible(ProviderId, Provider))
	{
		return false;
	}
	Providers.Add(ProviderId, Provider);
	return true;
}

bool UTerDialogueContext::UnregisterProvider(const FName ProviderId)
{
	return Providers.Remove(ProviderId) > 0;
}

UObject* UTerDialogueContext::FindProvider(const FName ProviderId) const
{
	const TObjectPtr<UObject>* Provider = Providers.Find(ProviderId);
	return Provider ? Provider->Get() : nullptr;
}

bool UTerDialogueContext::SetActionHandler(UObject* InActionHandler)
{
	if (InActionHandler
		&& !InActionHandler->GetClass()->ImplementsInterface(UTerDialogueActionHandler::StaticClass()))
	{
		return false;
	}
	ActionHandler = InActionHandler;
	return true;
}

bool UTerDialogueContext::ResolveArguments(
	const TArray<FTerDialogueFormatBinding>& Bindings,
	TArray<FNKMTextFormatArgument>& OutArguments,
	TArray<FTerDialogueDiagnostic>& OutDiagnostics) const
{
	OutArguments.Reset();
	OutDiagnostics.Reset();
	TSet<FString, FLocKeySetFuncs> ResolvedNames;
	for (const FTerDialogueFormatBinding& Binding : Bindings)
	{
		if (Binding.ArgumentName.IsEmpty() || Binding.ProviderId.IsNone() || Binding.ValueKey.IsNone()
			|| ResolvedNames.Contains(Binding.ArgumentName))
		{
			AddDiagnostic(OutDiagnostics, Binding.ArgumentName,
				LOCTEXT("InvalidBinding", "The format argument binding is incomplete or duplicated."));
			continue;
		}

		UObject* Provider = FindProvider(Binding.ProviderId);
		if (!Provider)
		{
			AddDiagnostic(OutDiagnostics, Binding.ArgumentName, FText::Format(
				LOCTEXT("ProviderNotFound", "Provider '{0}' is not registered."),
				FText::FromName(Binding.ProviderId)));
			continue;
		}

		FNKMTextFormatArgument Value;
		FText Error;
		const ETerDialogueResolveResult Result =
			ITerDialogueContextProvider::Execute_ResolveDialogueArgument(
				Provider, Binding.ValueKey, Binding.ArgumentType, Value, Error);
		if (Result != ETerDialogueResolveResult::Succeeded || Value.ArgumentType != Binding.ArgumentType)
		{
			AddDiagnostic(OutDiagnostics, Binding.ArgumentName,
				Error.IsEmpty() ? LOCTEXT("ResolveFailed", "The provider could not resolve this argument.") : Error);
			continue;
		}

		Value.ArgumentName = Binding.ArgumentName;
		OutArguments.Add(MoveTemp(Value));
		ResolvedNames.Add(Binding.ArgumentName);
	}
	return OutDiagnostics.IsEmpty();
}

bool UTerDialogueContext::FormatTextReference(
	const FNKMTextRef& TextReference,
	const TArray<FTerDialogueFormatBinding>& Bindings,
	FText& OutText,
	TArray<FTerDialogueDiagnostic>& OutDiagnostics) const
{
	FText Pattern;
	if (!TextReference.TryResolve(Pattern))
	{
		OutDiagnostics.Reset();
		AddDiagnostic(OutDiagnostics, FString(),
			FText::Format(LOCTEXT("TextNotFound", "Localized text '{0}' could not be resolved."),
				FText::FromString(TextReference.ToString())));
		OutText = FText::GetEmpty();
		return false;
	}

	const FTextFormat Format(Pattern);
	TArray<FString> RequiredArgumentNames;
	if (!Format.IsValid())
	{
		OutDiagnostics.Reset();
		AddDiagnostic(OutDiagnostics, FString(), LOCTEXT("InvalidRuntimeFormat", "Localized text has an invalid format pattern."));
		OutText = Pattern;
		return false;
	}
	Format.GetFormatArgumentNames(RequiredArgumentNames);

	TArray<FNKMTextFormatArgument> Arguments;
	if (!ResolveArguments(Bindings, Arguments, OutDiagnostics))
	{
		OutText = Pattern;
		return false;
	}
	TSet<FString, FLocKeySetFuncs> BoundNames;
	for (const FNKMTextFormatArgument& Argument : Arguments)
	{
		BoundNames.Add(Argument.ArgumentName);
	}
	bool bMatches = RequiredArgumentNames.Num() == BoundNames.Num();
	for (const FString& RequiredName : RequiredArgumentNames)
	{
		bMatches &= BoundNames.Contains(RequiredName);
	}
	if (!bMatches)
	{
		AddDiagnostic(OutDiagnostics, FString(),
			LOCTEXT("RuntimeArgumentMismatch", "Localized text arguments do not match the compiled Dialogue bindings."));
		OutText = Pattern;
		return false;
	}

	FNKMTextArgumentTypes Types;
	for (const auto& Argument : Arguments) { Types.Add(Argument.ArgumentName, Argument.ArgumentType); }
	TArray<FString> Errors, Warnings;
	if (!FNKMTextFormatValidator::Validate(Pattern.ToString(), FInternationalization::Get().GetCurrentLanguage()->GetName(), Types, Errors, Warnings))
	{
		for (const FString& Error : Errors) { AddDiagnostic(OutDiagnostics, FString(), FText::FromString(Error)); }
		OutText = Pattern;
		return false;
	}
	OutText = UNKMLocalizationTextLibrary::FormatText(Pattern, Arguments);
	return true;
}

#undef LOCTEXT_NAMESPACE
