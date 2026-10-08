#include "TerDialogueFormatBindingCustomization.h"

#include "TerDialogueProviderDiscovery.h"

#include "DetailWidgetRow.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IDetailChildrenBuilder.h"
#include "PropertyHandle.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/Text/STextBlock.h"
#include "Framework/Notifications/NotificationManager.h"

#define LOCTEXT_NAMESPACE "TerDialogueFormatBindingCustomization"

TSharedRef<IPropertyTypeCustomization> FTerDialogueFormatBindingCustomization::MakeInstance()
{
	return MakeShared<FTerDialogueFormatBindingCustomization>();
}

void FTerDialogueFormatBindingCustomization::CustomizeHeader(
	const TSharedRef<IPropertyHandle> StructPropertyHandle,
	FDetailWidgetRow& HeaderRow,
	IPropertyTypeCustomizationUtils& CustomizationUtils)
{
	HeaderRow.NameContent()
	[
		StructPropertyHandle->CreatePropertyNameWidget()
	]
	.ValueContent()
	.MinDesiredWidth(180.0f)
	[
		SNew(STextBlock)
		.Text_Lambda([StructPropertyHandle]()
		{
			if (!StructPropertyHandle->IsValidHandle())
			{
				return LOCTEXT("UnboundArgument", "Unbound Argument");
			}
			const TSharedPtr<IPropertyHandle> NameHandle =
				StructPropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerDialogueFormatBinding, ArgumentName));
			FString Name;
			return NameHandle.IsValid() && NameHandle->IsValidHandle()
				&& NameHandle->GetValue(Name) == FPropertyAccess::Success && !Name.IsEmpty()
				? FText::FromString(Name)
				: LOCTEXT("UnboundArgument", "Unbound Argument");
		})
	];
}

void FTerDialogueFormatBindingCustomization::CustomizeChildren(
	const TSharedRef<IPropertyHandle> StructPropertyHandle,
	IDetailChildrenBuilder& ChildBuilder,
	IPropertyTypeCustomizationUtils& CustomizationUtils)
{
	const TSharedPtr<IPropertyHandle> ArgumentNameHandle =
		StructPropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerDialogueFormatBinding, ArgumentName));
	ArgumentTypeHandle = StructPropertyHandle->GetChildHandle(
		GET_MEMBER_NAME_CHECKED(FTerDialogueFormatBinding, ArgumentType));
	ProviderIdHandle = StructPropertyHandle->GetChildHandle(
		GET_MEMBER_NAME_CHECKED(FTerDialogueFormatBinding, ProviderId));
	ValueKeyHandle = StructPropertyHandle->GetChildHandle(
		GET_MEMBER_NAME_CHECKED(FTerDialogueFormatBinding, ValueKey));

	ChildBuilder.AddProperty(ArgumentNameHandle.ToSharedRef());
	ChildBuilder.AddProperty(ArgumentTypeHandle.ToSharedRef());

	ChildBuilder.AddCustomRow(LOCTEXT("ProviderFilter", "Provider ID"))
	.NameContent()
	[
	ProviderIdHandle->CreatePropertyNameWidget(
			LOCTEXT("ProviderIdLabel", "Provider ID"),
			LOCTEXT("ProviderIdTooltip", "Select a registered provider or a compatible Blueprint discovered under /Game."))
	]
	.ValueContent()
	.MinDesiredWidth(220.0f)
	[
		SNew(SComboButton)
		.OnGetMenuContent(this, &FTerDialogueFormatBindingCustomization::BuildProviderMenu)
		.ButtonContent()
		[
			SNew(STextBlock).Text(this, &FTerDialogueFormatBindingCustomization::GetProviderLabel)
		]
	];

	ChildBuilder.AddCustomRow(LOCTEXT("ValueFilter", "Value Key"))
	.NameContent()
	[
		ValueKeyHandle->CreatePropertyNameWidget(
			LOCTEXT("ValueKeyLabel", "Value Key"),
			LOCTEXT("ValueKeyTooltip", "Stable value exposed by the selected provider class."))
	]
	.ValueContent()
	.MinDesiredWidth(220.0f)
	[
		SNew(SComboButton)
		.IsEnabled_Lambda([this]()
		{
			FName ProviderId;
			return ProviderIdHandle.IsValid()
				&& ProviderIdHandle->GetValue(ProviderId) == FPropertyAccess::Success
				&& !ProviderId.IsNone();
		})
		.OnGetMenuContent(this, &FTerDialogueFormatBindingCustomization::BuildValueMenu)
		.ButtonContent()
		[
			SNew(STextBlock).Text(this, &FTerDialogueFormatBindingCustomization::GetValueLabel)
		]
	];

	ArgumentTypeHandle->SetOnPropertyValueChanged(
		FSimpleDelegate::CreateSP(this, &FTerDialogueFormatBindingCustomization::HandleArgumentTypeChanged));
}

TSharedRef<SWidget> FTerDialogueFormatBindingCustomization::BuildProviderMenu()
{
	FMenuBuilder MenuBuilder(true, nullptr);
	MenuBuilder.AddMenuEntry(
		LOCTEXT("ClearProvider", "None"),
		LOCTEXT("ClearProviderTooltip", "Clear the provider and value selection."),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(
			this, &FTerDialogueFormatBindingCustomization::SelectProvider, FName())));
	MenuBuilder.AddMenuSeparator();
	TArray<FTerDialogueProviderCandidate> Candidates;
	FTerDialogueProviderDiscovery::GetProviderCandidates(Candidates);
	if (Candidates.IsEmpty())
	{
		MenuBuilder.AddMenuEntry(
			LOCTEXT("NoProviders", "No compatible providers found"),
			LOCTEXT("NoProvidersTooltip", "Create a Blueprint derived from TerDialogueValueMapProvider or register a class in Project Settings > Game > Ter Dialogue."),
			FSlateIcon(), FUIAction());
		return MenuBuilder.MakeWidget();
	}

	bool bAddedDiscoveredHeader = false;
	for (const FTerDialogueProviderCandidate& Candidate : Candidates)
	{
		if (!Candidate.bRegistered && !bAddedDiscoveredHeader)
		{
			MenuBuilder.AddMenuSeparator();
			MenuBuilder.AddSubMenu(
				LOCTEXT("DiscoveredProviders", "Discovered Blueprints"),
				LOCTEXT("DiscoveredProvidersTooltip", "Compatible provider Blueprints. Selecting one registers it in DefaultGame.ini."),
				FNewMenuDelegate::CreateLambda([this, Candidates](FMenuBuilder& SubMenu)
				{
					for (const FTerDialogueProviderCandidate& Discovered : Candidates)
					{
						if (Discovered.bRegistered)
						{
							continue;
						}
						SubMenu.AddMenuEntry(
							FText::FromName(Discovered.ProviderId),
							FText::Format(
								LOCTEXT("DiscoveredProviderTooltip", "{0}\nSelect to register this Blueprint as '{1}'."),
								FText::FromString(Discovered.SourceAsset.ToString()),
								FText::FromName(Discovered.ProviderId)),
							FSlateIcon(),
							FUIAction(FExecuteAction::CreateSP(
								this,
								&FTerDialogueFormatBindingCustomization::SelectProviderCandidate,
								Discovered)));
					}
				}));
			bAddedDiscoveredHeader = true;
			continue;
		}
		if (!Candidate.bRegistered)
		{
			continue;
		}
		MenuBuilder.AddMenuEntry(
			FText::FromName(Candidate.ProviderId),
			FText::FromString(Candidate.ProviderClass.ToSoftObjectPath().ToString()),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateSP(
				this, &FTerDialogueFormatBindingCustomization::SelectProvider, Candidate.ProviderId)));
	}
	return MenuBuilder.MakeWidget();
}

TSharedRef<SWidget> FTerDialogueFormatBindingCustomization::BuildValueMenu()
{
	FMenuBuilder MenuBuilder(true, nullptr);
	MenuBuilder.AddMenuEntry(
		LOCTEXT("ClearValue", "None"),
		LOCTEXT("ClearValueTooltip", "Clear the selected provider value."),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(
			this, &FTerDialogueFormatBindingCustomization::SelectValue, FName())));
	MenuBuilder.AddMenuSeparator();
	FName ProviderId;
	ProviderIdHandle->GetValue(ProviderId);
	TArray<FTerDialogueProvidedValueDescriptor> Descriptors;
	FText Error;
	if (!GetDefault<UTerDialogueSettings>()->GetProviderValueDescriptors(ProviderId, Descriptors, Error))
	{
		MenuBuilder.AddMenuEntry(Error, Error, FSlateIcon(), FUIAction());
		return MenuBuilder.MakeWidget();
	}

	const ENKMTextFormatArgumentType RequiredType = GetArgumentType();
	int32 CompatibleCount = 0;
	for (const FTerDialogueProvidedValueDescriptor& Descriptor : Descriptors)
	{
		if (Descriptor.ValueType != RequiredType)
		{
			continue;
		}
		++CompatibleCount;
		const FText Label = Descriptor.DisplayName.IsEmpty()
			? FText::FromName(Descriptor.ValueKey)
			: FText::Format(LOCTEXT("ValueLabelFormat", "{0} ({1})"),
				Descriptor.DisplayName, FText::FromName(Descriptor.ValueKey));
		MenuBuilder.AddMenuEntry(
			Label,
			Descriptor.Description,
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateSP(
				this, &FTerDialogueFormatBindingCustomization::SelectValue, Descriptor.ValueKey)));
	}
	if (CompatibleCount == 0)
	{
		MenuBuilder.AddMenuEntry(
			LOCTEXT("NoCompatibleValues", "No values match the selected C++ type"),
			LOCTEXT("NoCompatibleValuesTooltip", "Declare a matching value on the provider class defaults."),
			FSlateIcon(), FUIAction());
	}
	return MenuBuilder.MakeWidget();
}

FText FTerDialogueFormatBindingCustomization::GetProviderLabel() const
{
	FName ProviderId;
	return ProviderIdHandle.IsValid()
		&& ProviderIdHandle->GetValue(ProviderId) == FPropertyAccess::Success
		&& !ProviderId.IsNone()
		? FText::FromName(ProviderId)
		: LOCTEXT("SelectProvider", "Select Provider...");
}

FText FTerDialogueFormatBindingCustomization::GetValueLabel() const
{
	FName ValueKey;
	return ValueKeyHandle.IsValid()
		&& ValueKeyHandle->GetValue(ValueKey) == FPropertyAccess::Success
		&& !ValueKey.IsNone()
		? FText::FromName(ValueKey)
		: LOCTEXT("SelectValue", "Select Value...");
}

void FTerDialogueFormatBindingCustomization::SelectProvider(const FName ProviderId)
{
	ProviderIdHandle->SetValue(ProviderId);
	ValueKeyHandle->SetValue(NAME_None);
}

void FTerDialogueFormatBindingCustomization::SelectProviderCandidate(
	const FTerDialogueProviderCandidate Candidate)
{
	FText Error;
	if (!Candidate.bRegistered
		&& !FTerDialogueProviderDiscovery::RegisterDiscoveredProvider(
			Candidate.ProviderId, Candidate.ProviderClass, Error))
	{
		FNotificationInfo Notification(Error);
		Notification.ExpireDuration = 6.0f;
		FSlateNotificationManager::Get().AddNotification(Notification);
		return;
	}
	SelectProvider(Candidate.ProviderId);
}

void FTerDialogueFormatBindingCustomization::SelectValue(const FName ValueKey)
{
	ValueKeyHandle->SetValue(ValueKey);
}

void FTerDialogueFormatBindingCustomization::HandleArgumentTypeChanged()
{
	if (!IsCurrentValueCompatible())
	{
		ValueKeyHandle->SetValue(NAME_None);
	}
}

bool FTerDialogueFormatBindingCustomization::IsCurrentValueCompatible() const
{
	FName ProviderId;
	FName ValueKey;
	if (ProviderIdHandle->GetValue(ProviderId) != FPropertyAccess::Success
		|| ValueKeyHandle->GetValue(ValueKey) != FPropertyAccess::Success
		|| ProviderId.IsNone() || ValueKey.IsNone())
	{
		return false;
	}
	TArray<FTerDialogueProvidedValueDescriptor> Descriptors;
	FText Error;
	if (!GetDefault<UTerDialogueSettings>()->GetProviderValueDescriptors(ProviderId, Descriptors, Error))
	{
		return false;
	}
	const ENKMTextFormatArgumentType Type = GetArgumentType();
	return Descriptors.ContainsByPredicate([ValueKey, Type](const FTerDialogueProvidedValueDescriptor& Descriptor)
	{
		return Descriptor.ValueKey == ValueKey && Descriptor.ValueType == Type;
	});
}

ENKMTextFormatArgumentType FTerDialogueFormatBindingCustomization::GetArgumentType() const
{
	uint8 RawValue = static_cast<uint8>(ENKMTextFormatArgumentType::Text);
	if (ArgumentTypeHandle.IsValid())
	{
		ArgumentTypeHandle->GetValue(RawValue);
	}
	return static_cast<ENKMTextFormatArgumentType>(RawValue);
}

#undef LOCTEXT_NAMESPACE
