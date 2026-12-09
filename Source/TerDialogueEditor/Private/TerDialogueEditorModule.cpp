#include "Modules/ModuleManager.h"

#include "Dialogue/TerDialogueSettings.h"
#include "EdGraphUtilities.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "TerDialogueGraphEditorTypes.h"
#include "TerDialogueFormatBindingCustomization.h"
#include "PropertyEditorArchetypePolicy.h"
#include "PropertyEditorModule.h"
#include "SGraphNode.h"
#include "STerDialogueGraphEditor.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "FTerDialogueEditorModule"

namespace
{
	const FName DialogueEditorTabName(TEXT("TerDialogueGraphEditor"));

	class STerDialogueGraphNode final : public SGraphNode
	{
	public:
		SLATE_BEGIN_ARGS(STerDialogueGraphNode) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, UTerDialogueEdGraphNode* InNode)
		{
			GraphNode = InNode;
			SetCursor(EMouseCursor::CardinalCross);
			UpdateGraphNode();
		}

	protected:
		virtual TSharedRef<SWidget> CreateNodeContentArea() override
		{
			const TSharedRef<SWidget> PinArea = SGraphNode::CreateNodeContentArea();
			return SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(6.0f, 4.0f)
				[
					SNew(SBorder)
					.Visibility(this, &STerDialogueGraphNode::GetSourceTextVisibility)
					.BorderImage(FAppStyle::GetBrush(TEXT("ToolPanel.GroupBorder")))
					.Padding(8.0f)
					[
						SNew(SBox)
						.MinDesiredWidth(240.0f)
						.MaxDesiredWidth(360.0f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SNew(STextBlock)
								.Font(FAppStyle::GetFontStyle(TEXT("SmallFont")))
								.Text(this, &STerDialogueGraphNode::GetSourceTextHeading)
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 3.0f, 0.0f, 0.0f)
							[
								SNew(STextBlock)
								.AutoWrapText(true)
								.WrapTextAt(340.0f)
								.Text(this, &STerDialogueGraphNode::GetSourceText)
							]
						]
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					PinArea
				];
		}

	private:
		const UTerDialogueEdGraphNode* GetDialogueNode() const
		{
			return Cast<UTerDialogueEdGraphNode>(GraphNode);
		}

		EVisibility GetSourceTextVisibility() const
		{
			const UTerDialogueEdGraphNode* DialogueNode = GetDialogueNode();
			return DialogueNode
				&& (DialogueNode->NodeType == ETerDialogueNodeType::Line
					|| DialogueNode->NodeType == ETerDialogueNodeType::Choice)
				? EVisibility::Visible
				: EVisibility::Collapsed;
		}

		FText GetSourceTextHeading() const
		{
			const UTerDialogueEdGraphNode* DialogueNode = GetDialogueNode();
			return DialogueNode && DialogueNode->NodeType == ETerDialogueNodeType::Choice
				? LOCTEXT("ChoiceSourceTextHeading", "CHOICE SOURCE TEXT")
				: LOCTEXT("LineSourceTextHeading", "SOURCE TEXT");
		}

		FText GetSourceText() const
		{
			const UTerDialogueEdGraphNode* DialogueNode = GetDialogueNode();
			return DialogueNode ? DialogueNode->GetNodeSourceText() : FText::GetEmpty();
		}
	};

	class FTerDialogueGraphNodeFactory final : public FGraphPanelNodeFactory
	{
	public:
		virtual TSharedPtr<SGraphNode> CreateNode(UEdGraphNode* Node) const override
		{
			if (UTerDialogueEdGraphNode* DialogueNode = Cast<UTerDialogueEdGraphNode>(Node))
			{
				return SNew(STerDialogueGraphNode, DialogueNode);
			}
			return nullptr;
		}
	};
}

class FTerDialogueEditorModule final : public IModuleInterface, private PropertyEditorPolicy::IArchetypePolicy
{
public:
	virtual void StartupModule() override
	{
		if (!GIsEditor || IsRunningCommandlet())
		{
			return;
		}
		FModuleManager::LoadModuleChecked<IModuleInterface>(TEXT("StructUtilsEditor"));

		GraphNodeFactory = MakeShared<FTerDialogueGraphNodeFactory>();
		FEdGraphUtilities::RegisterVisualNodeFactory(GraphNodeFactory);

		FPropertyEditorModule& PropertyEditor =
			FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
		// The settings CDO's parent archetype lacks ActionSchemas. Give PropertyEditor
		// a copy of the loaded defaults with the correct layout for payload comparisons.
		DialogueSettingsDefaults.Reset(NewObject<UTerDialogueSettings>(GetTransientPackage(), NAME_None, RF_Transient));
		PropertyEditorPolicy::RegisterArchetypePolicy(this);
		PropertyEditor.RegisterCustomPropertyTypeLayout(
			TEXT("TerDialogueFormatBinding"),
			FOnGetPropertyTypeCustomizationInstance::CreateStatic(
				&FTerDialogueFormatBindingCustomization::MakeInstance));

		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
			DialogueEditorTabName,
			FOnSpawnTab::CreateRaw(this, &FTerDialogueEditorModule::SpawnDialogueEditorTab))
			.SetDisplayName(LOCTEXT("DialogueEditorTitle", "Ter Dialogue Editor"))
			.SetTooltipText(LOCTEXT("DialogueEditorTooltip", "Edit Dialogue JSON as a visual graph."));

		ToolMenusHandle = UToolMenus::RegisterStartupCallback(
			FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FTerDialogueEditorModule::RegisterMenus));
	}

	virtual void ShutdownModule() override
	{
		if (GraphNodeFactory.IsValid())
		{
			FEdGraphUtilities::UnregisterVisualNodeFactory(GraphNodeFactory);
			GraphNodeFactory.Reset();
		}
		if (FModuleManager::Get().IsModuleLoaded(TEXT("PropertyEditor")))
		{
			if (DialogueSettingsDefaults.IsValid())
			{
				PropertyEditorPolicy::UnregisterArchetypePolicy(this);
			}
			FModuleManager::GetModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"))
				.UnregisterCustomPropertyTypeLayout(TEXT("TerDialogueFormatBinding"));
		}
		DialogueSettingsDefaults.Reset();
		if (UToolMenus::Get())
		{
			UToolMenus::UnRegisterStartupCallback(ToolMenusHandle);
			UToolMenus::UnregisterOwner(this);
		}
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(DialogueEditorTabName);
		}
	}

private:
	UObject* GetArchetypeForObject(const UObject* Object) const override
	{
		if (Object && Object->HasAnyFlags(RF_ClassDefaultObject) && Object->GetClass() == UTerDialogueSettings::StaticClass())
		{
			return DialogueSettingsDefaults.Get();
		}

		return nullptr;
	}

	TSharedRef<SDockTab> SpawnDialogueEditorTab(const FSpawnTabArgs& Args)
	{
		const TSharedRef<STerDialogueGraphEditor> Editor = SNew(STerDialogueGraphEditor);
		const TSharedRef<SDockTab> Tab = SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[Editor];
		Tab->SetCanCloseTab(SDockTab::FCanCloseTab::CreateSP(
			Editor, &STerDialogueGraphEditor::CanCloseEditor));
		return Tab;
	}

	void RegisterMenus()
	{
		FToolMenuOwnerScoped Owner(this);
		UToolMenu* ToolsMenu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
		if (!ToolsMenu)
		{
			return;
		}

		FToolMenuSection& Section = ToolsMenu->FindOrAddSection(TEXT("NKMTools"));
		Section.AddMenuEntry(
			TEXT("OpenTerDialogueEditor"),
			LOCTEXT("OpenDialogueEditor", "Ter Dialogue Editor"),
			LOCTEXT("OpenDialogueEditorTooltip", "Open the JSON-backed visual Dialogue graph editor."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([]()
			{
				FGlobalTabmanager::Get()->TryInvokeTab(DialogueEditorTabName);
			})));
	}

	FDelegateHandle ToolMenusHandle;
	TSharedPtr<FGraphPanelNodeFactory> GraphNodeFactory;
	TStrongObjectPtr<UTerDialogueSettings> DialogueSettingsDefaults;
};

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FTerDialogueEditorModule, TerDialogueEditor);
