#include "Dialogue/NKMDialogueSettings.h"

#include "Dialogue/NKMDialogueContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(NKMDialogueSettings)

#define LOCTEXT_NAMESPACE "NKMDialogueSettings"

const FNKMDialogueProviderRegistration* UNKMDialogueSettings::FindProvider(const FName ProviderId) const
{
	return Providers.FindByPredicate([ProviderId](const FNKMDialogueProviderRegistration& Registration)
	{
		return Registration.ProviderId == ProviderId;
	});
}

bool UNKMDialogueSettings::GetProviderValueDescriptors(
	const FName ProviderId,
	TArray<FNKMDialogueProvidedValueDescriptor>& OutValues,
	FText& OutError) const
{
	OutValues.Reset();
	OutError = FText::GetEmpty();
	const FNKMDialogueProviderRegistration* Registration = FindProvider(ProviderId);
	if (!Registration)
	{
		OutError = FText::Format(
			LOCTEXT("ProviderNotRegistered", "Provider '{0}' is not registered in Project Settings > Game > NKM Dialogue."),
			FText::FromName(ProviderId));
		return false;
	}

	UClass* ProviderClass = Registration->ProviderClass.LoadSynchronous();
	if (!ProviderClass || !ProviderClass->ImplementsInterface(UNKMDialogueContextProvider::StaticClass()))
	{
		OutError = FText::Format(
			LOCTEXT("InvalidProviderClass", "Provider '{0}' has no valid class implementing NKMDialogueContextProvider."),
			FText::FromName(ProviderId));
		return false;
	}

	UObject* ProviderDefaults = ProviderClass->GetDefaultObject();
	INKMDialogueContextProvider::Execute_GetDialogueValueDescriptors(ProviderDefaults, OutValues);
	TSet<FName> SeenKeys;
	for (const FNKMDialogueProvidedValueDescriptor& Descriptor : OutValues)
	{
		if (Descriptor.ValueKey.IsNone() || SeenKeys.Contains(Descriptor.ValueKey))
		{
			OutError = FText::Format(
				LOCTEXT("InvalidProviderDescriptor", "Provider '{0}' exposes an empty or duplicate Value Key."),
				FText::FromName(ProviderId));
			OutValues.Reset();
			return false;
		}
		SeenKeys.Add(Descriptor.ValueKey);
	}
	return true;
}

bool UNKMDialogueSettings::IsProviderInstanceCompatible(
	const FName ProviderId,
	const UObject* Provider) const
{
	const FNKMDialogueProviderRegistration* Registration = FindProvider(ProviderId);
	if (!Registration)
	{
		// Preserve existing projects until they opt into the registry. Once configured,
		// every runtime provider must use one of the same stable IDs as authoring.
		return Providers.IsEmpty();
	}
	const UClass* ExpectedClass = Registration->ProviderClass.LoadSynchronous();
	return ExpectedClass && IsValid(Provider) && Provider->IsA(ExpectedClass);
}

#undef LOCTEXT_NAMESPACE
