#include "NKMDialogueFormatBindingCustomization.h"

#include "NKMDialogueProviderDiscovery.h"

#include "DetailWidgetRow.h"
#include "Dialogue/NKMDialogueSettings.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IDetailChildrenBuilder.h"
#include "PropertyHandle.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/Text/STextBlock.h"
#include "Framework/Notifications/NotificationManager.h"

#define LOCTEXT_NAMESPACE "NKMDialogueFormatBindingCustomization"

TSharedRef<IPropertyTypeCustomization> FNKMDialogueFormatBindingCustomization::MakeInstance()
{
	return MakeShared<FNKMDialogueFormatBindingCustomization>();
}

void FNKMDialogueFormatBindingCustomization::CustomizeHeader(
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
			const TSharedPtr<IPropertyHandle> NameHandle =
				StructPropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FNKMDialogueFormatBinding, ArgumentName));
			FName Name;
			return NameHandle.IsValid() && NameHandle->GetValue(Name) == FPropertyAccess::Success && !Name.IsNone()
				? FText::FromName(Name)
				: LOCTEXT("UnboundArgument", "Unbound Argument");
		})
	];
}

void FNKMDialogueFormatBindingCustomization::CustomizeChildren(
	const TSharedRef<IPropertyHandle> StructPropertyHandle,
	IDetailChildrenBuilder& ChildBuilder,
	IPropertyTypeCustomizationUtils& CustomizationUtils)
{
	const TSharedPtr<IPropertyHandle> ArgumentNameHandle =
		StructPropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FNKMDialogueFormatBinding, ArgumentName));
	ArgumentTypeHandle = StructPropertyHandle->GetChildHandle(
		GET_MEMBER_NAME_CHECKED(FNKMDialogueFormatBinding, ArgumentType));
	ProviderIdHandle = StructPropertyHandle->GetChildHandle(
		GET_MEMBER_NAME_CHECKED(FNKMDialogueFormatBinding, ProviderId));
	ValueKeyHandle = StructPropertyHandle->GetChildHandle(
		GET_MEMBER_NAME_CHECKED(FNKMDialogueFormatBinding, ValueKey));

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
		.OnGetMenuContent(this, &FNKMDialogueFormatBindingCustomization::BuildProviderMenu)
		.ButtonContent()
		[
			SNew(STextBlock).Text(this, &FNKMDialogueFormatBindingCustomization::GetProviderLabel)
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
		.OnGetMenuContent(this, &FNKMDialogueFormatBindingCustomization::BuildValueMenu)
		.ButtonContent()
		[
			SNew(STextBlock).Text(this, &FNKMDialogueFormatBindingCustomization::GetValueLabel)
		]
	];

	ArgumentTypeHandle->SetOnPropertyValueChanged(
		FSimpleDelegate::CreateSP(this, &FNKMDialogueFormatBindingCustomization::HandleArgumentTypeChanged));
}

TSharedRef<SWidget> FNKMDialogueFormatBindingCustomization::BuildProviderMenu()
{
	FMenuBuilder MenuBuilder(true, nullptr);
	MenuBuilder.AddMenuEntry(
		LOCTEXT("ClearProvider", "None"),
		LOCTEXT("ClearProviderTooltip", "Clear the provider and value selection."),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(
			this, &FNKMDialogueFormatBindingCustomization::SelectProvider, FName())));
	MenuBuilder.AddMenuSeparator();
	TArray<FNKMDialogueProviderCandidate> Candidates;
	FNKMDialogueProviderDiscovery::GetProviderCandidates(Candidates);
	if (Candidates.IsEmpty())
	{
		MenuBuilder.AddMenuEntry(
			LOCTEXT("NoProviders", "No compatible providers found"),
			LOCTEXT("NoProvidersTooltip", "Create a Blueprint derived from NKMDialogueValueMapProvider or register a class in Project Settings > Game > NKM Dialogue."),
			FSlateIcon(), FUIAction());
		return MenuBuilder.MakeWidget();
	}

	bool bAddedDiscoveredHeader = false;
	for (const FNKMDialogueProviderCandidate& Candidate : Candidates)
	{
		if (!Candidate.bRegistered && !bAddedDiscoveredHeader)
		{
			MenuBuilder.AddMenuSeparator();
			MenuBuilder.AddSubMenu(
				LOCTEXT("DiscoveredProviders", "Discovered Blueprints"),
				LOCTEXT("DiscoveredProvidersTooltip", "Compatible provider Blueprints. Selecting one registers it in DefaultGame.ini."),
				FNewMenuDelegate::CreateLambda([this, Candidates](FMenuBuilder& SubMenu)
				{
					for (const FNKMDialogueProviderCandidate& Discovered : Candidates)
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
								&FNKMDialogueFormatBindingCustomization::SelectProviderCandidate,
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
				this, &FNKMDialogueFormatBindingCustomization::SelectProvider, Candidate.ProviderId)));
	}
	return MenuBuilder.MakeWidget();
}

TSharedRef<SWidget> FNKMDialogueFormatBindingCustomization::BuildValueMenu()
{
	FMenuBuilder MenuBuilder(true, nullptr);
	MenuBuilder.AddMenuEntry(
		LOCTEXT("ClearValue", "None"),
		LOCTEXT("ClearValueTooltip", "Clear the selected provider value."),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(
			this, &FNKMDialogueFormatBindingCustomization::SelectValue, FName())));
	MenuBuilder.AddMenuSeparator();
	FName ProviderId;
	ProviderIdHandle->GetValue(ProviderId);
	TArray<FNKMDialogueProvidedValueDescriptor> Descriptors;
	FText Error;
	if (!GetDefault<UNKMDialogueSettings>()->GetProviderValueDescriptors(ProviderId, Descriptors, Error))
	{
		MenuBuilder.AddMenuEntry(Error, Error, FSlateIcon(), FUIAction());
		return MenuBuilder.MakeWidget();
	}

	const ENKMTextFormatArgumentType RequiredType = GetArgumentType();
	int32 CompatibleCount = 0;
	for (const FNKMDialogueProvidedValueDescriptor& Descriptor : Descriptors)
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
				this, &FNKMDialogueFormatBindingCustomization::SelectValue, Descriptor.ValueKey)));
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

FText FNKMDialogueFormatBindingCustomization::GetProviderLabel() const
{
	FName ProviderId;
	return ProviderIdHandle.IsValid()
		&& ProviderIdHandle->GetValue(ProviderId) == FPropertyAccess::Success
		&& !ProviderId.IsNone()
		? FText::FromName(ProviderId)
		: LOCTEXT("SelectProvider", "Select Provider...");
}

FText FNKMDialogueFormatBindingCustomization::GetValueLabel() const
{
	FName ValueKey;
	return ValueKeyHandle.IsValid()
		&& ValueKeyHandle->GetValue(ValueKey) == FPropertyAccess::Success
		&& !ValueKey.IsNone()
		? FText::FromName(ValueKey)
		: LOCTEXT("SelectValue", "Select Value...");
}

void FNKMDialogueFormatBindingCustomization::SelectProvider(const FName ProviderId)
{
	ProviderIdHandle->SetValue(ProviderId);
	ValueKeyHandle->SetValue(NAME_None);
}

void FNKMDialogueFormatBindingCustomization::SelectProviderCandidate(
	const FNKMDialogueProviderCandidate Candidate)
{
	FText Error;
	if (!Candidate.bRegistered
		&& !FNKMDialogueProviderDiscovery::RegisterDiscoveredProvider(
			Candidate.ProviderId, Candidate.ProviderClass, Error))
	{
		FNotificationInfo Notification(Error);
		Notification.ExpireDuration = 6.0f;
		FSlateNotificationManager::Get().AddNotification(Notification);
		return;
	}
	SelectProvider(Candidate.ProviderId);
}

void FNKMDialogueFormatBindingCustomization::SelectValue(const FName ValueKey)
{
	ValueKeyHandle->SetValue(ValueKey);
}

void FNKMDialogueFormatBindingCustomization::HandleArgumentTypeChanged()
{
	if (!IsCurrentValueCompatible())
	{
		ValueKeyHandle->SetValue(NAME_None);
	}
}

bool FNKMDialogueFormatBindingCustomization::IsCurrentValueCompatible() const
{
	FName ProviderId;
	FName ValueKey;
	if (ProviderIdHandle->GetValue(ProviderId) != FPropertyAccess::Success
		|| ValueKeyHandle->GetValue(ValueKey) != FPropertyAccess::Success
		|| ProviderId.IsNone() || ValueKey.IsNone())
	{
		return false;
	}
	TArray<FNKMDialogueProvidedValueDescriptor> Descriptors;
	FText Error;
	if (!GetDefault<UNKMDialogueSettings>()->GetProviderValueDescriptors(ProviderId, Descriptors, Error))
	{
		return false;
	}
	const ENKMTextFormatArgumentType Type = GetArgumentType();
	return Descriptors.ContainsByPredicate([ValueKey, Type](const FNKMDialogueProvidedValueDescriptor& Descriptor)
	{
		return Descriptor.ValueKey == ValueKey && Descriptor.ValueType == Type;
	});
}

ENKMTextFormatArgumentType FNKMDialogueFormatBindingCustomization::GetArgumentType() const
{
	uint8 RawValue = static_cast<uint8>(ENKMTextFormatArgumentType::Text);
	if (ArgumentTypeHandle.IsValid())
	{
		ArgumentTypeHandle->GetValue(RawValue);
	}
	return static_cast<ENKMTextFormatArgumentType>(RawValue);
}

#undef LOCTEXT_NAMESPACE
