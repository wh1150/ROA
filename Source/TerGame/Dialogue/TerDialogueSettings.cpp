#include "Dialogue/TerDialogueSettings.h"

#include "Dialogue/TerDialogueContext.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialogueSettings)

#define LOCTEXT_NAMESPACE "TerDialogueSettings"

const FTerDialogueActionSchema* UTerDialogueSettings::FindActionSchema(FGameplayTag Tag) const
{
	const FTerDialogueActionSchema* Found = nullptr;
	for (const auto& Schema : ActionSchemas)
	{
		if (Schema.ActionTag != Tag) { continue; }
		if (Found) { return nullptr; } // Ambiguous registrations must not silently pick an owner/type.
		Found = &Schema;
	}
	return Found;
}

const FTerDialogueProviderRegistration* UTerDialogueSettings::FindProvider(const FName ProviderId) const
{
	return Providers.FindByPredicate([ProviderId](const FTerDialogueProviderRegistration& Registration)
	{
		return Registration.ProviderId == ProviderId;
	});
}

#if WITH_EDITOR
bool UTerDialogueSettings::GetProviderValueDescriptors(
	const FName ProviderId,
	TArray<FTerDialogueProvidedValueDescriptor>& OutValues,
	FText& OutError) const
{
	OutValues.Reset();
	OutError = FText::GetEmpty();
	const FTerDialogueProviderRegistration* Registration = FindProvider(ProviderId);
	if (!Registration)
	{
		OutError = FText::Format(
			LOCTEXT("ProviderNotRegistered", "Provider '{0}' is not registered in Project Settings > Game > Ter Dialogue."),
			FText::FromName(ProviderId));
		return false;
	}

	UClass* ProviderClass = Registration->ProviderClass.LoadSynchronous();
	if (!ProviderClass || !ProviderClass->ImplementsInterface(UTerDialogueContextProvider::StaticClass()))
	{
		OutError = FText::Format(
			LOCTEXT("InvalidProviderClass", "Provider '{0}' has no valid class implementing TerDialogueContextProvider."),
			FText::FromName(ProviderId));
		return false;
	}

	UObject* ProviderDefaults = ProviderClass->GetDefaultObject();
	ITerDialogueContextProvider::Execute_GetDialogueValueDescriptors(ProviderDefaults, OutValues);
	TSet<FName> SeenKeys;
	for (const FTerDialogueProvidedValueDescriptor& Descriptor : OutValues)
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
#endif

bool UTerDialogueSettings::IsProviderInstanceCompatible(
	const FName ProviderId,
	const UObject* Provider) const
{
	const FTerDialogueProviderRegistration* Registration = FindProvider(ProviderId);
	if (!Registration)
	{
		// Preserve existing projects until they opt into the registry. Once configured,
		// every runtime provider must use one of the same stable IDs as authoring.
		return Providers.IsEmpty();
	}
	// A live instance keeps its class and superclass chain resident, including the registered base.
	const UClass* ExpectedClass = Registration->ProviderClass.Get();
	return ExpectedClass && IsValid(Provider) && Provider->IsA(ExpectedClass);
}

#undef LOCTEXT_NAMESPACE
