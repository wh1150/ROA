#pragma once

#include "IPropertyTypeCustomization.h"
#include "NKMTextRef.h"

class IPropertyHandle;
class SWidget;
struct FTerDialogueProviderCandidate;

class FTerDialogueFormatBindingCustomization final : public IPropertyTypeCustomization
{
public:
	static TSharedRef<IPropertyTypeCustomization> MakeInstance();

	virtual void CustomizeHeader(
		TSharedRef<IPropertyHandle> StructPropertyHandle,
		FDetailWidgetRow& HeaderRow,
		IPropertyTypeCustomizationUtils& CustomizationUtils) override;
	virtual void CustomizeChildren(
		TSharedRef<IPropertyHandle> StructPropertyHandle,
		IDetailChildrenBuilder& ChildBuilder,
		IPropertyTypeCustomizationUtils& CustomizationUtils) override;

private:
	TSharedRef<SWidget> BuildProviderMenu();
	TSharedRef<SWidget> BuildValueMenu();
	FText GetProviderLabel() const;
	FText GetValueLabel() const;
	void SelectProvider(FName ProviderId);
	void SelectProviderCandidate(FTerDialogueProviderCandidate Candidate);
	void SelectValue(FName ValueKey);
	void HandleArgumentTypeChanged();
	bool IsCurrentValueCompatible() const;
	ENKMTextFormatArgumentType GetArgumentType() const;

	TSharedPtr<IPropertyHandle> ArgumentTypeHandle;
	TSharedPtr<IPropertyHandle> ProviderIdHandle;
	TSharedPtr<IPropertyHandle> ValueKeyHandle;
};
