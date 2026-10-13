#if WITH_DEV_AUTOMATION_TESTS

#include "TerDialogueFormatBindingCustomization.h"
#include "TerDialogueGraphEditorTypes.h"
#include "DetailWidgetRow.h"
#include "IDetailTreeNode.h"
#include "IPropertyRowGenerator.h"
#include "Misc/AutomationTest.h"
#include "Modules/ModuleManager.h"
#include "PropertyHandle.h"
#include "UObject/StructOnScope.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	TSharedPtr<IPropertyHandle> FindFormatBindings(const TArray<TSharedRef<IDetailTreeNode>>& Nodes)
	{
		for (const auto& Node : Nodes)
		{
			const auto Handle = Node->CreatePropertyHandle();
			if (Handle.IsValid() && Handle->GetProperty()
				&& Handle->GetProperty()->GetFName() == TEXT("FormatBindings"))
			{
				return Handle;
			}
			TArray<TSharedRef<IDetailTreeNode>> Children;
			Node->GetChildren(Children, true);
			if (const auto Found = FindFormatBindings(Children)) { return Found; }
		}
		return nullptr;
	}

	class FFormatBindingCustomizationUtils final : public IPropertyTypeCustomizationUtils
	{
	public:
		virtual TSharedPtr<FAssetThumbnailPool> GetThumbnailPool() const override { return nullptr; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueFormatBindingHeaderTest,
	"Ter.Dialogue.Authoring.FormatBindingHeaderReadsStringArgument",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueFormatBindingHeaderTest::RunTest(const FString&)
{
	auto& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	FFormatBindingCustomizationUtils Utils;
	// Both Line and Choice use the same customization. Exercise real property handles and the header's Slate attribute.
	for (const UScriptStruct* Struct : {FTerDialogueNodeData::StaticStruct(), FTerDialogueEditorChoice::StaticStruct()})
	{
		const auto Data = MakeShared<FStructOnScope>(Struct);
		const auto Generator = PropertyEditor.CreatePropertyRowGenerator(FPropertyRowGeneratorArgs());
		Generator->OnRowsRefreshed().AddLambda([]() {});
		Generator->SetStructure(Data);
		const auto ArrayHandle = FindFormatBindings(Generator->GetRootTreeNodes());
		if (!TestTrue(TEXT("FormatBindings property exists"), ArrayHandle.IsValid())) { return false; }
		const auto Array = ArrayHandle->AsArray();
		if (!TestTrue(TEXT("FormatBindings is an array"), Array.IsValid())) { return false; }
		if (!TestTrue(TEXT("Adding a format binding succeeds"), Array->AddItem() == FPropertyAccess::Success)) { return false; }

		const auto Binding = Array->GetElement(0);
		const auto Name = Binding->GetChildHandle(GET_MEMBER_NAME_CHECKED(FTerDialogueFormatBinding, ArgumentName));
		if (!TestTrue(TEXT("ArgumentName is a string property"), Name.IsValid() && CastField<FStrProperty>(Name->GetProperty()))) { return false; }
		FDetailWidgetRow Header;
		const auto Customization = FTerDialogueFormatBindingCustomization::MakeInstance();
		Customization->CustomizeHeader(Binding, Header, Utils);
		if (!TestEqual(TEXT("Header uses the customized text widget"), Header.ValueWidget.Widget->GetType(), FName(TEXT("STextBlock")))) { return false; }
		const auto Text = StaticCastSharedRef<STextBlock>(Header.ValueWidget.Widget);
		const FString EmptyLabel = Text->GetText().ToString();
		TestFalse(TEXT("New empty argument has a fallback label"), EmptyLabel.IsEmpty());
		for (const FString Argument : {FString(TEXT("playerName")), FString(TEXT("None")), FString(TEXT("Count"))})
		{
			TestTrue(TEXT("Changing ArgumentName succeeds"), Name->SetValue(Argument) == FPropertyAccess::Success);
			TestEqual(TEXT("Header evaluates the real FString handle without a checked cast"), Text->GetText().ToString(), Argument);
		}
		TestTrue(TEXT("Clearing ArgumentName succeeds"), Name->SetValue(FString()) == FPropertyAccess::Success);
		TestEqual(TEXT("Clearing restores the fallback label"), Text->GetText().ToString(), EmptyLabel);
		TestTrue(TEXT("Deleting the binding succeeds"), Array->DeleteItem(0) == FPropertyAccess::Success);
		TestTrue(TEXT("Re-adding the binding succeeds"), Array->AddItem() == FPropertyAccess::Success);
		FDetailWidgetRow NewHeader;
		Customization->CustomizeHeader(Array->GetElement(0), NewHeader, Utils);
		TestEqual(TEXT("Re-added binding renders the empty header safely"),
			StaticCastSharedRef<STextBlock>(NewHeader.ValueWidget.Widget)->GetText().ToString(), EmptyLabel);
	}
	return true;
}

#endif
