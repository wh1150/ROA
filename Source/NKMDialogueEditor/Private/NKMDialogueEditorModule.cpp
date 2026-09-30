#include "Modules/ModuleManager.h"

#include "EdGraphUtilities.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "NKMDialogueGraphEditorTypes.h"
#include "NKMDialogueFormatBindingCustomization.h"
#include "PropertyEditorModule.h"
#include "SGraphNode.h"
#include "SNKMDialogueGraphEditor.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "FNKMDialogueEditorModule"

namespace
{
	const FName DialogueEditorTabName(TEXT("NKMDialogueGraphEditor"));

	class SNKMDialogueGraphNode final : public SGraphNode
	{
	public:
		SLATE_BEGIN_ARGS(SNKMDialogueGraphNode) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, UNKMDialogueEdGraphNode* InNode)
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
					.Visibility(this, &SNKMDialogueGraphNode::GetSourceTextVisibility)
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
								.Text(this, &SNKMDialogueGraphNode::GetSourceTextHeading)
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 3.0f, 0.0f, 0.0f)
							[
								SNew(STextBlock)
								.AutoWrapText(true)
								.WrapTextAt(340.0f)
								.Text(this, &SNKMDialogueGraphNode::GetSourceText)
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
		const UNKMDialogueEdGraphNode* GetDialogueNode() const
		{
			return Cast<UNKMDialogueEdGraphNode>(GraphNode);
		}

		EVisibility GetSourceTextVisibility() const
		{
			const UNKMDialogueEdGraphNode* DialogueNode = GetDialogueNode();
			return DialogueNode
				&& (DialogueNode->NodeType == ENKMDialogueNodeType::Line
					|| DialogueNode->NodeType == ENKMDialogueNodeType::Choice)
				? EVisibility::Visible
				: EVisibility::Collapsed;
		}

		FText GetSourceTextHeading() const
		{
			const UNKMDialogueEdGraphNode* DialogueNode = GetDialogueNode();
			return DialogueNode && DialogueNode->NodeType == ENKMDialogueNodeType::Choice
				? LOCTEXT("ChoiceSourceTextHeading", "CHOICE SOURCE TEXT")
				: LOCTEXT("LineSourceTextHeading", "SOURCE TEXT");
		}

		FText GetSourceText() const
		{
			const UNKMDialogueEdGraphNode* DialogueNode = GetDialogueNode();
			return DialogueNode ? DialogueNode->GetNodeSourceText() : FText::GetEmpty();
		}
	};

	class FNKMDialogueGraphNodeFactory final : public FGraphPanelNodeFactory
	{
	public:
		virtual TSharedPtr<SGraphNode> CreateNode(UEdGraphNode* Node) const override
		{
			if (UNKMDialogueEdGraphNode* DialogueNode = Cast<UNKMDialogueEdGraphNode>(Node))
			{
				return SNew(SNKMDialogueGraphNode, DialogueNode);
			}
			return nullptr;
		}
	};
}

class FNKMDialogueEditorModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		if (!GIsEditor || IsRunningCommandlet())
		{
			return;
		}

		GraphNodeFactory = MakeShared<FNKMDialogueGraphNodeFactory>();
		FEdGraphUtilities::RegisterVisualNodeFactory(GraphNodeFactory);

		FPropertyEditorModule& PropertyEditor =
			FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
		PropertyEditor.RegisterCustomPropertyTypeLayout(
			TEXT("NKMDialogueFormatBinding"),
			FOnGetPropertyTypeCustomizationInstance::CreateStatic(
				&FNKMDialogueFormatBindingCustomization::MakeInstance));

		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
			DialogueEditorTabName,
			FOnSpawnTab::CreateRaw(this, &FNKMDialogueEditorModule::SpawnDialogueEditorTab))
			.SetDisplayName(LOCTEXT("DialogueEditorTitle", "NKM Dialogue Editor"))
			.SetTooltipText(LOCTEXT("DialogueEditorTooltip", "Edit Dialogue JSON as a visual graph."));

		ToolMenusHandle = UToolMenus::RegisterStartupCallback(
			FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FNKMDialogueEditorModule::RegisterMenus));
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
			FModuleManager::GetModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"))
				.UnregisterCustomPropertyTypeLayout(TEXT("NKMDialogueFormatBinding"));
		}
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
	TSharedRef<SDockTab> SpawnDialogueEditorTab(const FSpawnTabArgs& Args)
	{
		const TSharedRef<SNKMDialogueGraphEditor> Editor = SNew(SNKMDialogueGraphEditor);
		const TSharedRef<SDockTab> Tab = SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[Editor];
		Tab->SetCanCloseTab(SDockTab::FCanCloseTab::CreateSP(
			Editor, &SNKMDialogueGraphEditor::CanCloseEditor));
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
			TEXT("OpenNKMDialogueEditor"),
			LOCTEXT("OpenDialogueEditor", "NKM Dialogue Editor"),
			LOCTEXT("OpenDialogueEditorTooltip", "Open the JSON-backed visual Dialogue graph editor."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([]()
			{
				FGlobalTabmanager::Get()->TryInvokeTab(DialogueEditorTabName);
			})));
	}

	FDelegateHandle ToolMenusHandle;
	TSharedPtr<FGraphPanelNodeFactory> GraphNodeFactory;
};

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FNKMDialogueEditorModule, NKMDialogueEditor);
