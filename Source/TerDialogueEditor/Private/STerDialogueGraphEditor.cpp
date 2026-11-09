#include "STerDialogueGraphEditor.h"
#include "Dialogue/TerDialogueActionPayload.h"

#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "DesktopPlatformModule.h"
#include "DirectoryWatcherModule.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraph/EdGraphSchema.h"
#include "EdGraphUtilities.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/GenericCommands.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "GraphEditor.h"
#include "GraphEditAction.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "IDesktopPlatform.h"
#include "IDirectoryWatcher.h"
#include "IDetailsView.h"
#include "Misc/FileHelper.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "TerDialogueEditorSettings.h"
#include "TerDialoguePathSettings.h"
#include "TerDialogueProjectPaths.h"
#include "TerDialogueGraphEditorTypes.h"
#include "TerDialogueLocalizationAdapter.h"
#include "NKMLocalizationPublishTransaction.h"
#include "Internationalization/LocKeyFuncs.h"
#include "TerDialogueTranslationStatus.h"
#include "NKMLocalizationSettings.h"
#include "NKMTextIdentityMigration.h"
#include "NKMLocalizationValidator.h"
#include "ObjectTools.h"
#include "PropertyEditorModule.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "ScopedTransaction.h"
#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "ISourceControlState.h"
#include "SGraphPalette.h"
#include "SourceControlOperations.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Input/SSearchableComboBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STreeView.h"

#define LOCTEXT_NAMESPACE "STerDialogueGraphEditor"

class STerDialogueGraphPalette final : public SGraphPalette
{
public:
	SLATE_BEGIN_ARGS(STerDialogueGraphPalette) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		SGraphPalette::Construct(SGraphPalette::FArguments().AutoExpandActionMenu(true));
	}

	void SetGraph(UTerDialogueEdGraph* InGraph)
	{
		Graph = InGraph;
		RefreshActionsList(false);
	}

protected:
	virtual void CollectAllActions(FGraphActionListBuilderBase& OutAllActions) override
	{
		UTerDialogueEdGraph* DialogueGraph = Graph.Get();
		if (!DialogueGraph || !DialogueGraph->GetSchema())
		{
			return;
		}

		FGraphContextMenuBuilder ContextBuilder(DialogueGraph);
		DialogueGraph->GetSchema()->GetGraphContextActions(ContextBuilder);
		OutAllActions.Append(ContextBuilder);
	}

private:
	TWeakObjectPtr<UTerDialogueEdGraph> Graph;
};

namespace
{
	FString ResolveProjectPath(const FString& Path)
	{
		return TerDialogueProjectPaths::Resolve(Path);
	}

	FString NodeTypeToString(const ETerDialogueNodeType NodeType)
	{
		if (const UEnum* Enum = StaticEnum<ETerDialogueNodeType>())
		{
			return Enum->GetNameStringByValue(static_cast<int64>(NodeType));
		}
		return FString();
	}

	FString FormatArgumentTypeToString(const ENKMTextFormatArgumentType Type)
	{
		switch (Type)
		{
		case ENKMTextFormatArgumentType::Text: return TEXT("FText");
		case ENKMTextFormatArgumentType::Integer: return TEXT("int64");
		case ENKMTextFormatArgumentType::Number: return TEXT("double");
		case ENKMTextFormatArgumentType::Gender: return TEXT("ENKMTextGender");
		default: return TEXT("FText");
		}
	}

	bool AddFormatBindings(
		const TArray<FTerDialogueFormatBinding>& Bindings,
		const TSharedRef<FJsonObject>& TextObject,
		FString& OutError)
	{
		FString SourceText;
		if (!TextObject->TryGetStringField(TEXT("source"), SourceText))
		{
			OutError = TEXT("Formatted text requires a source string.");
			return false;
		}
		const FTextFormat Format = FTextFormat::FromString(SourceText);
		if (!Format.IsValid())
		{
			OutError = TEXT("Source contains an invalid FText format pattern.");
			return false;
		}
		TArray<FString> ArgumentNames;
		Format.GetFormatArgumentNames(ArgumentNames);
		TSet<FString, FLocKeySetFuncs> RequiredNames;
		for (const FString& ArgumentName : ArgumentNames)
		{
			RequiredNames.Add(ArgumentName);
		}

		TSet<FString, FLocKeySetFuncs> Names;
		TArray<TSharedPtr<FJsonValue>> Values;
		for (const FTerDialogueFormatBinding& Binding : Bindings)
		{
			if (Binding.ArgumentName.IsEmpty() || Binding.ProviderId.IsNone() || Binding.ValueKey.IsNone()
				|| Names.Contains(Binding.ArgumentName))
			{
				OutError = TEXT("Format arguments require unique names, providers, and value keys.");
				return false;
			}
			Names.Add(Binding.ArgumentName);
			const TSharedRef<FJsonObject> Value = MakeShared<FJsonObject>();
			Value->SetStringField(TEXT("name"), Binding.ArgumentName);
			Value->SetStringField(TEXT("type"), FormatArgumentTypeToString(Binding.ArgumentType));
			Value->SetStringField(TEXT("provider"), Binding.ProviderId.ToString());
			Value->SetStringField(TEXT("key"), Binding.ValueKey.ToString());
			Values.Add(MakeShared<FJsonValueObject>(Value));
		}
		bool bArgumentsMatch = Names.Num() == RequiredNames.Num();
		for (const FString& RequiredName : RequiredNames)
		{
			bArgumentsMatch &= Names.Contains(RequiredName);
		}
		if (!bArgumentsMatch)
		{
			OutError = TEXT("Format argument bindings do not match the source pattern.");
			return false;
		}
		if (!Values.IsEmpty())
		{
			TextObject->SetArrayField(TEXT("arguments"), Values);
		}
		return true;
	}

	UTerDialogueEdGraphNode* GetLinkedTarget(const UTerDialogueEdGraphNode& Node, const FName PinName)
	{
		const UEdGraphPin* OutputPin = Node.GetOutputPin(PinName);
		return OutputPin && OutputPin->LinkedTo.Num() == 1
			? Cast<UTerDialogueEdGraphNode>(OutputPin->LinkedTo[0]->GetOwningNode())
			: nullptr;
	}

	bool AddTargetField(
		const UTerDialogueEdGraphNode& Node,
		const FName PinName,
		const TCHAR* FieldName,
		const TSharedRef<FJsonObject>& JsonNode,
		FString& OutError)
	{
		const UTerDialogueEdGraphNode* Target = GetLinkedTarget(Node, PinName);
		if (!Target || Target->NodeId.IsNone())
		{
			OutError = FString::Printf(TEXT("Node '%s' requires a connected %s target."),
				*Node.NodeId.ToString(), FieldName);
			return false;
		}
		JsonNode->SetStringField(FieldName, Target->NodeId.ToString());
		return true;
	}

	FLinearColor TranslationStatusColor(const ETerDialogueTranslationStatus State)
	{
		switch (State)
		{
		case ETerDialogueTranslationStatus::Native: return FLinearColor(0.10f, 0.32f, 0.72f);
		case ETerDialogueTranslationStatus::Translated: return FLinearColor(0.12f, 0.55f, 0.20f);
		case ETerDialogueTranslationStatus::NotGenerated: return FLinearColor(0.72f, 0.55f, 0.08f);
		case ETerDialogueTranslationStatus::Stale: return FLinearColor(0.85f, 0.38f, 0.05f);
		case ETerDialogueTranslationStatus::Invalid: return FLinearColor(0.70f, 0.08f, 0.48f);
		default: return FLinearColor(0.72f, 0.08f, 0.10f);
		}
	}
}

void STerDialogueGraphEditor::Construct(const FArguments& InArgs)
{
	CommandList = MakeShared<FUICommandList>();
	CommandList->MapAction(
		FGenericCommands::Get().Delete,
		FExecuteAction::CreateSP(this, &STerDialogueGraphEditor::DeleteSelectedNodes),
		FCanExecuteAction::CreateSP(this, &STerDialogueGraphEditor::CanDeleteSelectedNodes));
	CommandList->MapAction(
		FGenericCommands::Get().Undo,
		FExecuteAction::CreateLambda([]() { if (GEditor) { GEditor->UndoTransaction(); } }));
	CommandList->MapAction(
		FGenericCommands::Get().Redo,
		FExecuteAction::CreateLambda([]() { if (GEditor) { GEditor->RedoTransaction(); } }));
	CommandList->MapAction(
		FGenericCommands::Get().Copy,
		FExecuteAction::CreateSP(this, &STerDialogueGraphEditor::CopySelectedNodes),
		FCanExecuteAction::CreateSP(this, &STerDialogueGraphEditor::CanCopySelectedNodes));
	CommandList->MapAction(
		FGenericCommands::Get().Cut,
		FExecuteAction::CreateSP(this, &STerDialogueGraphEditor::CutSelectedNodes),
		FCanExecuteAction::CreateSP(this, &STerDialogueGraphEditor::CanCopySelectedNodes));
	CommandList->MapAction(
		FGenericCommands::Get().Paste,
		FExecuteAction::CreateSP(this, &STerDialogueGraphEditor::PasteNodes),
		FCanExecuteAction::CreateSP(this, &STerDialogueGraphEditor::CanPasteNodes));
	CommandList->MapAction(
		FGenericCommands::Get().Duplicate,
		FExecuteAction::CreateSP(this, &STerDialogueGraphEditor::DuplicateSelectedNodes),
		FCanExecuteAction::CreateSP(this, &STerDialogueGraphEditor::CanCopySelectedNodes));

	FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	FDetailsViewArgs DetailsArgs;
	DetailsArgs.bAllowSearch = true;
	DetailsArgs.bHideSelectionTip = true;
	DetailsArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	DetailsView = PropertyEditor.CreateDetailView(DetailsArgs);
	DetailsView->OnFinishedChangingProperties().AddSP(this, &STerDialogueGraphEditor::HandleDetailsChanged);

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(4.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Refresh", "Refresh Sources"))
				.OnClicked(this, &STerDialogueGraphEditor::HandleRefreshClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("PathSettings", "Path Settings"))
				.OnClicked(this, &STerDialogueGraphEditor::HandlePathSettingsClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("NewDialogueJson", "New JSON"))
				.ToolTipText(LOCTEXT(
					"NewDialogueJsonTooltip",
					"Create a new Dialogue JSON inside a registered RuleSet source folder."))
				.OnClicked(this, &STerDialogueGraphEditor::HandleNewClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton).Text(LOCTEXT("DeleteSource", "Delete JSON"))
				.IsEnabled_Lambda([this]() { return CurrentSource.IsValid(); })
				.OnClicked(this, &STerDialogueGraphEditor::HandleDeleteSourceClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton).Text(LOCTEXT("RestoreDeletedSource", "Restore Deleted JSON"))
				.IsEnabled_Lambda([this]() { return !DeletedSourceBackupPath.IsEmpty(); })
				.OnClicked(this, &STerDialogueGraphEditor::HandleRestoreDeletedSourceClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Reload", "Reload JSON"))
				.IsEnabled_Lambda([this]() { return CurrentSource.IsValid(); })
				.OnClicked(this, &STerDialogueGraphEditor::HandleReloadClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Save", "Save JSON"))
				.IsEnabled_Lambda([this]() { return Graph.IsValid(); })
				.OnClicked(this, &STerDialogueGraphEditor::HandleSaveClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Compile", "Save + Compile"))
				.IsEnabled_Lambda([this]() { return Graph.IsValid(); })
				.OnClicked(this, &STerDialogueGraphEditor::HandleCompileClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("MigrateAllLegacyChoiceKeys", "Migrate Legacy Keys"))
				.ToolTipText(LOCTEXT(
					"MigrateAllLegacyChoiceKeysTooltip",
					"Preview and migrate generated Line/Choice keys. Back up JSON, PO and archives; preserve translations, then recompile Dialogue and String Tables."))
				.OnClicked(this, &STerDialogueGraphEditor::HandleMigrateAllClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("CleanStaleDialogueAssets", "Clean Stale Assets"))
				.ToolTipText(LOCTEXT("CleanStaleDialogueAssetsTooltip", "Preview and remove generated Dialogue assets whose registered JSON source no longer exists."))
				.OnClicked(this, &STerDialogueGraphEditor::HandleCleanStaleAssetsClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Undo", "Undo"))
				.OnClicked(this, &STerDialogueGraphEditor::HandleUndoClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Redo", "Redo"))
				.OnClicked(this, &STerDialogueGraphEditor::HandleRedoClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("RestoreBackup", "Restore Backup"))
				.IsEnabled_Lambda([this]()
				{
					return CurrentSource.IsValid()
						&& IFileManager::Get().FileExists(*(CurrentSource->Path + TEXT(".bak")));
				})
				.OnClicked(this, &STerDialogueGraphEditor::HandleRestoreBackupClicked)
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8.0f, 2.0f)
			[
				SNew(STextBlock)
				.Text(this, &STerDialogueGraphEditor::GetStatusText)
				.ColorAndOpacity(this, &STerDialogueGraphEditor::GetStatusColor)
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(4.0f, 0.0f, 4.0f, 4.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.0f)
			[
				SNew(STextBlock).Text(LOCTEXT("TranslationCultureLabel", "Translation culture"))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SAssignNew(CultureComboBox, SComboBox<TSharedPtr<FString>>)
				.OptionsSource(&CultureOptions)
				.OnGenerateWidget(this, &STerDialogueGraphEditor::GenerateCultureOption)
				.OnSelectionChanged(this, &STerDialogueGraphEditor::HandleCultureChanged)
				[
					SNew(STextBlock).Text(this, &STerDialogueGraphEditor::GetSelectedCultureText)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("RefreshTranslationStatus", "Refresh Status"))
				.OnClicked(this, &STerDialogueGraphEditor::HandleRefreshTranslationsClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("NextTranslationIssue", "Next Issue"))
				.IsEnabled_Lambda([this]() { return !TranslationIssueNodes.IsEmpty(); })
				.OnClicked(this, &STerDialogueGraphEditor::HandleNextTranslationIssueClicked)
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8.0f, 2.0f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(this, &STerDialogueGraphEditor::GetTranslationSummaryText)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.0f, 0.0f, 4.0f, 4.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2.0f)
			[
				SAssignNew(NodeSearchBox, SSearchBox)
				.HintText(LOCTEXT("NodeSearchHint", "Find NodeId, TextId, speaker, source text, action, or sub-dialogue..."))
				.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type CommitType)
				{
					if (CommitType == ETextCommit::OnEnter)
					{
						HandleFindNodeClicked();
					}
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton).Text(LOCTEXT("FindNextNode", "Find Next")).OnClicked(this, &STerDialogueGraphEditor::HandleFindNodeClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton).Text(LOCTEXT("PreviewDefaultPath", "Preview Path")).OnClicked(this, &STerDialogueGraphEditor::HandlePreviewPathClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton).Text(LOCTEXT("OpenLocalizationForNode", "Localization / Copy Key")).OnClicked(this, &STerDialogueGraphEditor::HandleOpenLocalizationClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton).Text(LOCTEXT("OpenSubDialogue", "Open Sub-Dialogue"))
				.IsEnabled_Lambda([this]() { const auto* Node = GetSelectedDialogueNode(); return Node && Node->NodeType == ETerDialogueNodeType::SubDialogue; })
				.OnClicked(this, &STerDialogueGraphEditor::HandleOpenSubDialogue)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SBox).WidthOverride(240.f)
				.Visibility_Lambda([this]() { const auto* Node = GetSelectedDialogueNode(); return Node && Node->NodeType == ETerDialogueNodeType::Jump ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					SAssignNew(JumpTargetCombo, SSearchableComboBox)
					.OptionsSource(&JumpTargetOptions)
					.bAlwaysSelectItem(true) // Enter must commit an item previously highlighted by keyboard navigation.
					.OnComboBoxOpening(this, &STerDialogueGraphEditor::RefreshJumpTargets)
					.OnGenerateWidget_Lambda([](TSharedPtr<FString> Id) { return SNew(STextBlock).Text(FText::FromString(Id ? *Id : FString())); })
					.OnSelectionChanged(this, &STerDialogueGraphEditor::HandleJumpTargetChanged)
					[ SNew(STextBlock).Text(this, &STerDialogueGraphEditor::GetJumpTargetText) ]
				]
			]
		]
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			SNew(SSplitter)
			+ SSplitter::Slot().Value(0.20f)
			[
				SNew(SBorder)
				.Padding(4.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(2.0f)
					[
						SNew(STextBlock).Text(LOCTEXT("SourcesHeading", "Dialogue Sources"))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2.0f)
					[
						SAssignNew(SourceSearchBox, SSearchBox).HintText(LOCTEXT("SourceSearchHint", "Search file or folder name..."))
						.OnTextChanged_Lambda([this](const FText& Text) { SourceQuery = Text.ToString().TrimStartAndEnd(); RebuildSourceTree(); })
					]
					+ SVerticalBox::Slot().FillHeight(0.58f).Padding(2.0f)
					[
						SAssignNew(SourceList, STreeView<TSharedPtr<FTerDialogueSourceItem>>)
						.TreeItemsSource(&SourceRoots)
						.OnGetChildren_Lambda([](TSharedPtr<FTerDialogueSourceItem> Item, TArray<TSharedPtr<FTerDialogueSourceItem>>& Children) { if (Item) { Children = Item->Children; } })
						.OnExpansionChanged_Lambda([this](TSharedPtr<FTerDialogueSourceItem> Item, bool bExpanded)
						{
							if (!bRestoringSourceTree && SourceQuery.IsEmpty() && Item && Item->bFolder)
							{ if (bExpanded) { ExpandedSourceFolders.Add(Item->Key); } else { ExpandedSourceFolders.Remove(Item->Key); } }
						})
						.OnSelectionChanged_Lambda([this](TSharedPtr<FTerDialogueSourceItem> Item, ESelectInfo::Type Info)
						{ if (Info == ESelectInfo::OnMouseClick && Item && !Item->bFolder) { OpenSource(Item); SyncSourceSelection(); } })
						.OnGenerateRow(this, &STerDialogueGraphEditor::GenerateSourceRow)
						.OnMouseButtonDoubleClick(this, &STerDialogueGraphEditor::HandleSourceDoubleClicked)
						.OnContextMenuOpening_Lambda([this]() -> TSharedPtr<SWidget>
						{
							const auto Selected = SourceList->GetSelectedItems();
							if (Selected.Num() != 1 || Selected[0]->bFolder) { return nullptr; }
							const auto Item = Selected[0];
							FMenuBuilder Menu(true, nullptr);
							Menu.AddMenuEntry(LOCTEXT("DeleteSelectedSource", "Delete JSON"), LOCTEXT("DeleteSelectedSourceTooltip", "Remove this JSON with a recoverable backup; generated assets and translations remain."),
								FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &STerDialogueGraphEditor::DeleteSourceFromMenu, Item)));
							return Menu.MakeWidget();
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2.0f, 8.0f, 2.0f, 2.0f)
					[
						SNew(STextBlock).Text(LOCTEXT("PaletteHeading", "Node Palette (drag onto graph)"))
					]
					+ SVerticalBox::Slot().FillHeight(0.42f).Padding(2.0f)
					[
						SAssignNew(Palette, STerDialogueGraphPalette)
					]
				]
			]
			+ SSplitter::Slot().Value(0.58f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(4.0f)
				[
					SNew(SBorder)
					.Padding(8.0f, 5.0f)
					[
						SNew(STextBlock)
						.AutoWrapText(true)
						.Text(LOCTEXT(
							"FlowLegend",
							"HOW TO CONNECT: drag an output to the target node's blue FLOW IN.  "
							"NEXT = sequential flow | CASE/DEFAULT = automatic condition result | CHOICE = player-selected route | "
							"purple JUMP TARGET = immediate redirect inside this same Dialogue."))
					]
				]
				+ SVerticalBox::Slot().FillHeight(1.0f).Padding(4.0f, 0.0f, 4.0f, 4.0f)
				[
					SAssignNew(GraphHost, SBox)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("SelectSource", "Double-click a Dialogue JSON source to open its graph."))
						.Justification(ETextJustify::Center)
					]
				]
			]
			+ SSplitter::Slot().Value(0.22f)
			[
				DetailsView.ToSharedRef()
			]
		]
	];

	RefreshSources(false);
	if (Sources.Num() == 1)
	{
		OpenSource(Sources[0], false);
	}
}

STerDialogueGraphEditor::~STerDialogueGraphEditor()
{
	StopWatchingCurrentSource();
	if (Graph.IsValid() && GraphChangedHandle.IsValid())
	{
		Graph->RemoveOnGraphChangedHandler(GraphChangedHandle);
	}
	UTerDialogueEdGraphNode::ClearLocalizationStatus();
}

void STerDialogueGraphEditor::Tick(
	const FGeometry& AllottedGeometry,
	const double InCurrentTime,
	const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (InCurrentTime >= NextDirtyCheckTime)
	{
		NextDirtyCheckTime = InCurrentTime + 0.25;
		UpdateDirtyState();
	}
	if (bExternalCheckPending && InCurrentTime - ExternalChangeDetectedAt >= 0.30)
	{
		bExternalCheckPending = false;
		ProcessExternalSourceChange();
	}
}

bool STerDialogueGraphEditor::CanCloseEditor()
{
	return ConfirmSaveOrDiscard(LOCTEXT("CloseEditorAction", "closing the Dialogue Editor"));
}

void STerDialogueGraphEditor::RefreshSources(const bool bCheckUnsavedChanges)
{
	if (bCheckUnsavedChanges
		&& !ConfirmSaveOrDiscard(LOCTEXT("RefreshSourcesAction", "refreshing Dialogue sources")))
	{
		return;
	}

	StopWatchingCurrentSource();
	if (Graph.IsValid() && GraphChangedHandle.IsValid())
	{
		Graph->RemoveOnGraphChangedHandler(GraphChangedHandle);
	}
	GraphChangedHandle.Reset();
	GraphEditor.Reset(); RefreshJumpTargets();
	UTerDialogueEdGraphNode::ClearLocalizationStatus();
	Sources.Reset();
	RebuildSourceTree();
	CurrentSource.Reset();
	if (DetailsView.IsValid()) { DetailsView->SetObject(nullptr); }
	Graph.Reset();
	GraphEditor.Reset();
	if (Palette.IsValid())
	{
		Palette->SetGraph(nullptr);
	}
	SavedSemanticJson.Reset();
	LastObservedSourceText.Reset();
	SavedLayoutPositions.Reset();
	bSemanticDirty = false;
	bLayoutDirty = false;
	bChoiceKeyMigrationPending = false;
	PendingLegacyChoiceKeyMigrationCount = 0;
	bExternalChangePending = false;
	if (GraphHost.IsValid())
	{
		GraphHost->SetContent(SNew(STextBlock).Text(LOCTEXT("SelectAfterRefresh", "Double-click a Dialogue JSON source.")));
	}
	if (DetailsView.IsValid())
	{
		DetailsView->SetObject(nullptr);
	}

	FString Error;
	const FString RuleSetPath = GetDefault<UTerDialogueEditorSettings>()->RuleSetFile.FilePath;
	if (!FTerDialogueCompiler::LoadRuleSet(RuleSetPath, RuleSet, Error))
	{
		SetStatus(Error, true);
		return;
	}

	for (int32 RuleIndex = 0; RuleIndex < RuleSet.Rules.Num(); ++RuleIndex)
	{
		TArray<FString> RuleSources;
		if (!FTerDialogueCompiler::DiscoverSources(RuleSet.Rules[RuleIndex], RuleSources, Error))
		{
			SetStatus(Error, true);
			return;
		}
		for (const FString& SourcePath : RuleSources)
		{
			TSharedPtr<FTerDialogueSourceItem>& Item = Sources.Add_GetRef(MakeShared<FTerDialogueSourceItem>());
			Item->Path = ResolveProjectPath(SourcePath);
			Item->RuleIndex = RuleIndex;
		}
	}
	Sources.Sort([](const TSharedPtr<FTerDialogueSourceItem>& A, const TSharedPtr<FTerDialogueSourceItem>& B)
	{
		return A->Path < B->Path;
	});
	RebuildSourceTree();
	RebuildLocalizationIndex();
	if (!TerDialoguePathSettings::CheckInventory(RuleSet, RuleSetPath, !Sources.IsEmpty(), Error))
	{
		SetStatus(Error, true);
		return;
	}
	SetStatus(FString::Printf(TEXT("Found %d Dialogue sources."), Sources.Num()));
}

FReply STerDialogueGraphEditor::HandlePathSettingsClicked()
{
	if (!ConfirmSaveOrDiscard(LOCTEXT("EditPathRules", "editing Dialogue path rules"))) return FReply::Handled();
	const TWeakPtr<STerDialogueGraphEditor> WeakThis = SharedThis(this);
	TerDialoguePathSettings::Open(GetDefault<UTerDialogueEditorSettings>()->RuleSetFile.FilePath,
		[WeakThis](const FString& Path, FString& Error)
		{
			const auto Editor = WeakThis.Pin();
			return Editor.IsValid()
				&& Editor->ConfirmSaveOrDiscard(LOCTEXT("ApplyPathRules", "applying Dialogue path rules"))
				&& Editor->PrepareFileForWrite(Path, Error);
		},
		[WeakThis]() { if (const auto Editor = WeakThis.Pin()) Editor->RefreshSources(false); });
	return FReply::Handled();
}

void STerDialogueGraphEditor::OpenSource(
	const TSharedPtr<FTerDialogueSourceItem>& Item,
	const bool bCheckUnsavedChanges)
{
	if (!Item.IsValid() || Item->bFolder)
	{
		return;
	}
	if (bCheckUnsavedChanges && CurrentSource && CurrentSource->RuleIndex == Item->RuleIndex && FPaths::IsSamePath(CurrentSource->Path, Item->Path)) { return; }
	if (bCheckUnsavedChanges && CurrentSource.IsValid()
		&& !ConfirmSaveOrDiscard(LOCTEXT("OpenSourceAction", "opening another Dialogue source")))
	{
		return;
	}
	FString Error;
	if (!LoadGraphFromSource(*Item, Error))
	{
		SetStatus(Error, true);
		return;
	}
	CurrentSource = Item;
	SyncSourceSelection(true);
	RebuildGraphWidget();
	CaptureSavedState(LastObservedSourceText);
	StartWatchingCurrentSource();
	FString OpenStatus = LastLayoutWarning.IsEmpty()
		? FString::Printf(TEXT("Opened %s"), *FPaths::GetCleanFilename(Item->Path))
		: FString::Printf(TEXT("Opened %s; %s"),
			*FPaths::GetCleanFilename(Item->Path), *LastLayoutWarning);
	if (bChoiceKeyMigrationPending)
	{
		OpenStatus += FString::Printf(
			TEXT("; migrated %d legacy Choice localization key(s) in memory. Save JSON to persist."),
			PendingLegacyChoiceKeyMigrationCount);
	}
	SetStatus(OpenStatus, !LastLayoutWarning.IsEmpty());
}

bool STerDialogueGraphEditor::LoadGraphFromSource(const FTerDialogueSourceItem& Item, FString& OutError)
{
	PendingLegacyChoiceKeyMigrationCount = 0;
	bChoiceKeyMigrationPending = false;
	if (!RuleSet.Rules.IsValidIndex(Item.RuleIndex))
	{
		OutError = TEXT("Dialogue source has no matching RuleSet rule.");
		return false;
	}
	FString SourceText;
	if (!FFileHelper::LoadFileToString(SourceText, *Item.Path))
	{
		OutError = FString::Printf(TEXT("Failed to read '%s'."), *Item.Path);
		return false;
	}
	LastLayoutWarning.Reset();

	TStrongObjectPtr<UTerDialogueScriptDataAsset> ParsedAsset(
		NewObject<UTerDialogueScriptDataAsset>(GetTransientPackage()));
	TArray<FName> SpeakerIds;
	TArray<FTerDialogueLocalizationSourceRecord> LocalizationRecords;
	if (!FTerDialogueCompiler::ParseSource(
			SourceText,
			RuleSet.Rules[Item.RuleIndex],
			*ParsedAsset,
			SpeakerIds,
			LocalizationRecords,
			OutError))
	{
		return false;
	}

	TMap<FName, FString> SourceByTextId;
	for (const FTerDialogueLocalizationSourceRecord& Record : LocalizationRecords)
	{
		SourceByTextId.Add(Record.TextId, Record.Source);
	}

	if (Graph.IsValid() && GraphChangedHandle.IsValid())
	{
		Graph->RemoveOnGraphChangedHandler(GraphChangedHandle);
	}
	GraphChangedHandle.Reset();
	UTerDialogueEdGraphNode::ClearLocalizationStatus();
	if (DetailsView.IsValid()) { DetailsView->SetObject(nullptr); }
	Graph.Reset(NewObject<UTerDialogueEdGraph>(GetTransientPackage(), NAME_None, RF_Transactional));
	Graph->Schema = UTerDialogueEdGraphSchema::StaticClass();
	Graph->DialogueId = ParsedAsset->DialogueId;
	Graph->ExecutionMode = ParsedAsset->ExecutionMode;
	Graph->StyleTag = ParsedAsset->Presentation.StyleTag;
	Graph->EnterCueTag = ParsedAsset->Presentation.EnterCueTag;
	Graph->ExitCueTag = ParsedAsset->Presentation.ExitCueTag;
	Graph->SourcePath = Item.Path;
	Graph->RuleId = RuleSet.Rules[Item.RuleIndex].Id;
	Graph->SetNextSourceOrder(ParsedAsset->Nodes.Num());

	TMap<FName, UTerDialogueEdGraphNode*> NodesById;
	for (int32 Index = 0; Index < ParsedAsset->Nodes.Num(); ++Index)
	{
		const FTerDialogueNodeData& Data = ParsedAsset->Nodes[Index];
		UTerDialogueEdGraphNode* Node = NewObject<UTerDialogueEdGraphNode>(Graph.Get(), NAME_None, RF_Transactional);
		Node->NodeType = Data.Type;
		Node->NodeId = Data.NodeId;
		Node->DelaySeconds = Data.DelaySeconds;
		Node->ParallelLaneCount = Data.ParallelTargets.IsEmpty() ? 2 : Data.ParallelTargets.Num();
		Node->bUIVisible = Data.bUIVisible;
		Node->SpeakerId = Data.SpeakerId;
		Node->TextId = Data.TextId;
		Node->SourceText = SourceByTextId.FindRef(Data.TextId);
		Node->FormatBindings = Data.FormatBindings;
		Node->EmotionTag = Data.EmotionTag;
		Node->PresentationCueTag = Data.PresentationCueTag;
		Node->VoiceAsset = Data.VoiceAsset;
		Node->MinimumDisplaySeconds = Data.MinimumDisplaySeconds;
		Node->AdvancePolicy = Data.AdvancePolicy;
		Node->bContinueImmediately = Data.bContinueImmediately;
		Node->ActionId = Data.ActionId;
		Node->ActionTag = Data.ActionTag;
		Node->ActionWaitPolicy = Data.ActionWaitPolicy;
		Node->ActionTimeoutSeconds = Data.ActionTimeoutSeconds;
		Node->ActionPayload = Data.ActionPayload;
		Node->ResultKey = Data.ResultKey; Node->ExecutionFailureTarget = Data.ExecutionFailureTarget;
		Node->bAllowActionSkip = Data.bAllowActionSkip; Node->bSkipFireAndForget = Data.bSkipFireAndForget;
		Node->SubDialogueResultExports = Data.SubDialogueResultExports;
		Node->ActionPayloadVersion = Data.ActionPayloadVersion;
		Node->SubDialogueAsset = Data.SubDialogueAsset;
		for (const FTerDialogueMetadataValue& Parameter : Data.ActionData)
		{
			if (!Parameter.FieldId.IsNone())
			{
				Node->ActionParameters.Add(Parameter.FieldId, Parameter.NameValue);
			}
		}
		for (const FTerDialogueMetadataValue& Metadata : Data.PresentationData)
		{
			if (Metadata.FieldId == TEXT("EnterMotion"))
			{
				Node->EnterMotionTag = Metadata.GameplayTagValue;
			}
			else if (Metadata.FieldId == TEXT("TextFormat") && Metadata.NameValue == TEXT("RichText"))
			{
				Node->TextFormat = ETerDialogueEditorTextFormat::RichText;
			}
		}
		for (const FTerDialogueBranchCase& RuntimeCase : Data.BranchCases)
		{
			FTerDialogueEditorBranchCase& EditorCase = Node->BranchCases.AddDefaulted_GetRef();
			EditorCase.CaseId = RuntimeCase.CaseId;
			EditorCase.ConditionType = RuntimeCase.Condition.TypeTag == TerDialogueTags::Condition_GameplayTagQuery
				? ETerDialogueEditorConditionType::GameplayTagQuery
				: ETerDialogueEditorConditionType::GameplayTag;
			EditorCase.ConditionTag = RuntimeCase.Condition.ValueTag;
			EditorCase.AllTags = RuntimeCase.Condition.AllTags;
			EditorCase.AnyTags = RuntimeCase.Condition.AnyTags;
			EditorCase.ConditionSource = RuntimeCase.Condition.Source;
			EditorCase.Result = RuntimeCase.Condition.Result;
			EditorCase.NoneTags = RuntimeCase.Condition.NoneTags;
			EditorCase.bNegate = RuntimeCase.Condition.bNegate;
		}
		for (const FTerDialogueChoice& RuntimeChoice : Data.Choices)
		{
			FTerDialogueEditorChoice& EditorChoice = Node->Choices.AddDefaulted_GetRef();
			EditorChoice.ChoiceId = RuntimeChoice.ChoiceId;
			EditorChoice.TextId = RuntimeChoice.TextId;
			EditorChoice.SourceText = SourceByTextId.FindRef(RuntimeChoice.TextId);
			EditorChoice.FormatBindings = RuntimeChoice.FormatBindings;
		}
		Node->SourceOrder = Index;
		Node->NodePosX = Index * 300;
		Node->NodePosY = Data.Type == ETerDialogueNodeType::Branch ? -120 : 0;
		Graph->AddNode(Node, false, false);
		Node->CreateNewGuid();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		PendingLegacyChoiceKeyMigrationCount += Node->GetLegacyChoiceTextIdMigrationCount();
		NodesById.Add(Node->NodeId, Node);
	}
	bChoiceKeyMigrationPending = PendingLegacyChoiceKeyMigrationCount > 0;

	for (const FTerDialogueNodeData& Data : ParsedAsset->Nodes)
	{
		UTerDialogueEdGraphNode* const* SourceNode = NodesById.Find(Data.NodeId);
		if (!SourceNode)
		{
			continue;
		}
		auto Link = [&](const FName OutputPinName, const FName TargetId)
		{
			UTerDialogueEdGraphNode* const* TargetNode = NodesById.Find(TargetId);
			if (TargetNode && (*SourceNode)->GetOutputPin(OutputPinName) && (*TargetNode)->GetInputPin())
			{
				(*SourceNode)->GetOutputPin(OutputPinName)->MakeLinkTo((*TargetNode)->GetInputPin());
			}
		};
		switch (Data.Type)
		{
		case ETerDialogueNodeType::Entry:
		case ETerDialogueNodeType::Line:
		case ETerDialogueNodeType::Delay:
		case ETerDialogueNodeType::SetUIVisibility:
		case ETerDialogueNodeType::Join:
		case ETerDialogueNodeType::Merge:
		case ETerDialogueNodeType::Action:
		case ETerDialogueNodeType::SubDialogue:
			Link(UTerDialogueEdGraphNode::NextPinName, Data.NextNodeId);
			break;
		case ETerDialogueNodeType::Fork:
		case ETerDialogueNodeType::Parallel:
			for (int32 Index = 0; Index < Data.ParallelTargets.Num(); ++Index)
			{ Link(UTerDialogueEdGraphNode::MakeParallelPinName(Index), Data.ParallelTargets[Index]); }
			Link(TEXT("JoinBoundary"), Data.JoinNodeId);
			break;
		case ETerDialogueNodeType::Branch:
			for (const FTerDialogueBranchCase& BranchCase : Data.BranchCases)
			{
				Link(UTerDialogueEdGraphNode::MakeCasePinName(BranchCase.CaseId), BranchCase.TargetNodeId);
			}
			Link(UTerDialogueEdGraphNode::DefaultPinName, Data.DefaultNodeId);
			break;
		case ETerDialogueNodeType::Choice:
			for (const FTerDialogueChoice& Choice : Data.Choices)
			{
				Link(UTerDialogueEdGraphNode::MakeChoicePinName(Choice.ChoiceId), Choice.TargetNodeId);
			}
			break;
		case ETerDialogueNodeType::Jump: Link(UTerDialogueEdGraphNode::TargetPinName, Data.JumpTargetNodeId); break;
		case ETerDialogueNodeType::Return:
		case ETerDialogueNodeType::End: break;
		}
	}
	LoadLayout(Item.Path, LastLayoutWarning);
	LastObservedSourceText = SourceText;
	return true;
}

void STerDialogueGraphEditor::RebuildGraphWidget()
{
	if (!Graph.IsValid() || !GraphHost.IsValid())
	{
		return;
	}
	SGraphEditor::FGraphEditorEvents Events;
	Events.OnSelectionChanged = SGraphEditor::FOnSelectionChanged::CreateSP(
		this, &STerDialogueGraphEditor::HandleGraphSelectionChanged);
	Events.OnNodeDoubleClicked = FSingleNodeEvent::CreateSP(this, &STerDialogueGraphEditor::HandleNodeDoubleClicked);
	GraphEditor = SNew(SGraphEditor)
		.AdditionalCommands(CommandList)
		.GraphToEdit(Graph.Get())
		.GraphEvents(Events)
		.IsEditable(true)
		.ShowGraphStateOverlay(false);
	GraphChangedHandle = Graph->AddOnGraphChangedHandler(
		FOnGraphChanged::FDelegate::CreateSP(this, &STerDialogueGraphEditor::HandleGraphChanged));
	GraphHost->SetContent(GraphEditor.ToSharedRef());
	DetailsView->SetObject(Graph.Get());
	if (Palette.IsValid())
	{
		Palette->SetGraph(Graph.Get());
	}
	RefreshTranslationStatus();
}

void STerDialogueGraphEditor::HandleDetailsChanged(const FPropertyChangedEvent& Event)
{
	if (Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UTerDialogueEdGraphNode, ActionTag))
	{ RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &STerDialogueGraphEditor::RefreshPayloadDetails)); }
}
EActiveTimerReturnType STerDialogueGraphEditor::RefreshPayloadDetails(double, float)
{
	if (DetailsView.IsValid()) { DetailsView->ForceRefresh(); }
	return EActiveTimerReturnType::Stop;
}

void STerDialogueGraphEditor::HandleGraphChanged(const FEdGraphEditAction& Action)
{
	// Rebuild nested StructUtils handles after a CallInEditor payload type reset, outside its callback.
	for (const UEdGraphNode* Raw : Action.Nodes)
	{
		if (const auto* Node = Cast<UTerDialogueEdGraphNode>(Raw); Node && Node->NodeType == ETerDialogueNodeType::Action)
		{ RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &STerDialogueGraphEditor::RefreshPayloadDetails)); break; }
	}
	RefreshJumpTargets();
	if (!bUpdatingTranslationStatus)
	{
		RefreshTranslationStatus();
		FString ValidationError;
		FString IgnoredJson;
		if (!BuildJson(IgnoredJson, ValidationError))
		{
			SetStatus(FString::Printf(TEXT("Validation: %s"), *ValidationError), true);
		}
	}
}

void STerDialogueGraphEditor::HandleGraphSelectionChanged(const TSet<UObject*>& Selection)
{
	TArray<UObject*> SelectedObjects;
	for (UObject* Object : Selection)
	{
		SelectedObjects.Add(Object);
	}
	if (SelectedObjects.IsEmpty() && Graph.IsValid())
	{
		SelectedObjects.Add(Graph.Get());
	}
	DetailsView->SetObjects(SelectedObjects);
	RefreshJumpTargets();
}

void STerDialogueGraphEditor::DeleteSelectedNodes()
{
	if (!GraphEditor.IsValid())
	{
		return;
	}
	const FGraphPanelSelectionSet SelectedNodes = GraphEditor->GetSelectedNodes();
	const FScopedTransaction Transaction(LOCTEXT("DeleteDialogueNodes", "Delete Dialogue Nodes"));
	if (Graph.IsValid())
	{
		Graph->Modify();
	}
	GraphEditor->ClearSelectionSet();
	for (UObject* Selected : SelectedNodes)
	{
		if (UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(Selected))
		{
			Node->Modify();
			Node->DestroyNode();
		}
	}
}

bool STerDialogueGraphEditor::CanDeleteSelectedNodes() const
{
	return GraphEditor.IsValid() && GraphEditor->GetSelectedNodes().Num() > 0;
}

bool STerDialogueGraphEditor::CanCopySelectedNodes() const
{
	if (!GraphEditor.IsValid())
	{
		return false;
	}
	for (UObject* Object : GraphEditor->GetSelectedNodes())
	{
		const UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(Object);
		if (Node && Node->NodeType != ETerDialogueNodeType::Entry && Node->CanDuplicateNode())
		{
			return true;
		}
	}
	return false;
}

void STerDialogueGraphEditor::CopySelectedNodes()
{
	if (!GraphEditor.IsValid())
	{
		return;
	}
	TSet<UObject*> NodesToCopy;
	for (UObject* Object : GraphEditor->GetSelectedNodes())
	{
		UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(Object);
		if (Node && Node->NodeType != ETerDialogueNodeType::Entry && Node->CanDuplicateNode())
		{
			Node->PrepareForCopying();
			NodesToCopy.Add(Node);
		}
	}
	FString ExportedText;
	FEdGraphUtilities::ExportNodesToText(NodesToCopy, ExportedText);
	FPlatformApplicationMisc::ClipboardCopy(*ExportedText);
}

void STerDialogueGraphEditor::CutSelectedNodes()
{
	CopySelectedNodes();
	if (GraphEditor.IsValid())
	{
		for (UObject* Object : GraphEditor->GetSelectedNodes())
		{
			if (const UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(Object);
				Node && Node->NodeType == ETerDialogueNodeType::Entry)
			{
				GraphEditor->SetNodeSelection(const_cast<UTerDialogueEdGraphNode*>(Node), false);
			}
		}
	}
	DeleteSelectedNodes();
}

bool STerDialogueGraphEditor::CanPasteNodes() const
{
	FString ClipboardText;
	FPlatformApplicationMisc::ClipboardPaste(ClipboardText);
	return Graph.IsValid() && FEdGraphUtilities::CanImportNodesFromText(Graph.Get(), ClipboardText);
}

void STerDialogueGraphEditor::PasteNodes()
{
	if (!Graph.IsValid() || !GraphEditor.IsValid())
	{
		return;
	}
	FString ClipboardText;
	FPlatformApplicationMisc::ClipboardPaste(ClipboardText);
	if (!FEdGraphUtilities::CanImportNodesFromText(Graph.Get(), ClipboardText))
	{
		return;
	}

	const FScopedTransaction Transaction(LOCTEXT("PasteDialogueNodes", "Paste Dialogue Nodes"));
	Graph->Modify();
	GraphEditor->ClearSelectionSet();
	TSet<UEdGraphNode*> ImportedNodes;
	FEdGraphUtilities::ImportNodesFromText(Graph.Get(), ClipboardText, ImportedNodes);
	FVector2D Average(0.0f, 0.0f);
	for (UEdGraphNode* Imported : ImportedNodes)
	{
		Average.X += Imported->NodePosX;
		Average.Y += Imported->NodePosY;
	}
	if (!ImportedNodes.IsEmpty())
	{
		Average /= static_cast<float>(ImportedNodes.Num());
	}
	const FVector2f PasteLocation = GraphEditor->GetPasteLocation2f();
	for (UEdGraphNode* Imported : ImportedNodes)
	{
		UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(Imported);
		if (!Node || Node->NodeType == ETerDialogueNodeType::Entry)
		{
			if (Node)
			{
				Node->DestroyNode();
			}
			continue;
		}
		Node->Modify();
		Node->NodePosX = static_cast<int32>(Node->NodePosX - Average.X + PasteLocation.X);
		Node->NodePosY = static_cast<int32>(Node->NodePosY - Average.Y + PasteLocation.Y);
		Node->SnapToGrid(16);
		Node->SourceOrder = Graph->AllocateSourceOrder();
		Node->RegenerateIdentity();
		GraphEditor->SetNodeSelection(Node, true);
	}
	Graph->NotifyGraphChanged();
}

void STerDialogueGraphEditor::DuplicateSelectedNodes()
{
	CopySelectedNodes();
	PasteNodes();
}

bool STerDialogueGraphEditor::SaveCurrentSource(FString& OutError)
{
	FNKMLocalizationTargetLock TargetLock;
	if (!TargetLock.Acquire(OutError)) { return false; }
	if (!Graph.IsValid() || !CurrentSource.IsValid() || !GetCurrentRule())
	{
		OutError = TEXT("No Dialogue source is open.");
		return false;
	}
	if (bExternalChangePending
		&& FMessageDialog::Open(
			EAppMsgType::YesNo,
			LOCTEXT(
				"OverwriteExternalDialogueChange",
				"The Dialogue JSON changed on disk after it was opened. Overwrite the external changes with the current graph?"))
			!= EAppReturnType::Yes)
	{
		OutError = TEXT("Save cancelled because the source has external changes.");
		return false;
	}

	FString JsonText;
	if (!BuildJson(JsonText, OutError))
	{
		return false;
	}

	TStrongObjectPtr<UTerDialogueScriptDataAsset> ValidationAsset(
		NewObject<UTerDialogueScriptDataAsset>(GetTransientPackage()));
	TArray<FName> SpeakerIds;
	TArray<FTerDialogueLocalizationSourceRecord> LocalizationRecords;
	if (!FTerDialogueCompiler::ParseSource(
			JsonText, *GetCurrentRule(), *ValidationAsset, SpeakerIds, LocalizationRecords, OutError))
	{
		return false;
	}
	if (!PrepareFileForWrite(CurrentSource->Path, OutError)
		|| !PrepareFileForWrite(GetLayoutPath(CurrentSource->Path), OutError))
	{
		return false;
	}

	const FString BackupPath = CurrentSource->Path + TEXT(".bak");
	if (IFileManager::Get().FileExists(*CurrentSource->Path)
		&& IFileManager::Get().Copy(*BackupPath, *CurrentSource->Path, true, true) != COPY_OK)
	{
		OutError = FString::Printf(TEXT("Failed to create recovery backup '%s'."), *BackupPath);
		return false;
	}

	const FString TemporaryPath = CurrentSource->Path + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(
			JsonText, *TemporaryPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("Failed to write temporary file '%s'."), *TemporaryPath);
		return false;
	}
	if (!IFileManager::Get().Move(*CurrentSource->Path, *TemporaryPath, true, true))
	{
		IFileManager::Get().Delete(*TemporaryPath);
		OutError = FString::Printf(TEXT("Failed to replace '%s'."), *CurrentSource->Path);
		return false;
	}

	FString LayoutError;
	if (!SaveLayout(LayoutError))
	{
		SavedSemanticJson = JsonText;
		LastObservedSourceText = JsonText;
		bSemanticDirty = false;
		bChoiceKeyMigrationPending = false;
		PendingLegacyChoiceKeyMigrationCount = 0;
		bExternalChangePending = false;
		OutError = FString::Printf(TEXT("Dialogue JSON saved, but layout metadata failed: %s"), *LayoutError);
		return false;
	}

	CaptureSavedState(JsonText);
	bChoiceKeyMigrationPending = false;
	PendingLegacyChoiceKeyMigrationCount = 0;
	bExternalChangePending = false;
	return true;
}

bool STerDialogueGraphEditor::PrepareFileForWrite(const FString& Path, FString& OutError) const
{
	if (!IFileManager::Get().FileExists(*Path) || !IFileManager::Get().IsReadOnly(*Path))
	{
		return true;
	}

	ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
	if (Provider.IsEnabled())
	{
		const FSourceControlStatePtr State = Provider.GetState(Path, EStateCacheUsage::ForceUpdate);
		if (State.IsValid() && State->CanCheckout()
			&& Provider.Execute(ISourceControlOperation::Create<FCheckOut>(), Path) == ECommandResult::Succeeded
			&& !IFileManager::Get().IsReadOnly(*Path))
		{
			return true;
		}
	}

	OutError = FString::Printf(TEXT("'%s' is read-only. Check it out in source control before saving."), *Path);
	return false;
}

bool STerDialogueGraphEditor::RestoreBackup(FString& OutError)
{
	FNKMLocalizationTargetLock TargetLock;
	if (!TargetLock.Acquire(OutError)) { return false; }
	if (!CurrentSource.IsValid())
	{
		OutError = TEXT("No Dialogue source is open.");
		return false;
	}
	const FString BackupPath = CurrentSource->Path + TEXT(".bak");
	if (!IFileManager::Get().FileExists(*BackupPath))
	{
		OutError = TEXT("No recovery backup exists for this Dialogue.");
		return false;
	}
	if (!PrepareFileForWrite(CurrentSource->Path, OutError)
		|| IFileManager::Get().Copy(*CurrentSource->Path, *BackupPath, true, true) != COPY_OK)
	{
		if (OutError.IsEmpty())
		{
			OutError = FString::Printf(TEXT("Failed to restore '%s'."), *BackupPath);
		}
		return false;
	}
	OpenSource(CurrentSource, false);
	return true;
}

void STerDialogueGraphEditor::FocusNodeReferencedByError(const FString& Error)
{
	if (!Graph.IsValid() || !GraphEditor.IsValid())
	{
		return;
	}
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(RawNode);
			Node && ((!Node->NodeId.IsNone() && Error.Contains(Node->NodeId.ToString()))
				|| (!Node->TextId.IsNone() && Error.Contains(Node->TextId.ToString()))
				|| Node->Choices.ContainsByPredicate([&Error](const FTerDialogueEditorChoice& Choice)
				{
					return (!Choice.ChoiceId.IsNone() && Error.Contains(Choice.ChoiceId.ToString()))
						|| (!Choice.TextId.IsNone() && Error.Contains(Choice.TextId.ToString()));
				})))
		{
			GraphEditor->JumpToNode(Node, false, true);
			return;
		}
	}
}

bool STerDialogueGraphEditor::BuildJson(FString& OutJson, FString& OutError) const
{
	if (!Graph.IsValid() || Graph->DialogueId.IsNone())
	{
		OutError = TEXT("Dialogue identity is required.");
		return false;
	}

	TArray<UTerDialogueEdGraphNode*> Nodes;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(RawNode))
		{
			Nodes.Add(Node);
		}
	}
	Nodes.Sort([](const UTerDialogueEdGraphNode& A, const UTerDialogueEdGraphNode& B)
	{
		return A.SourceOrder < B.SourceOrder;
	});

	UTerDialogueEdGraphNode* EntryNode = nullptr;
	TSet<FName> NodeIds;
	for (UTerDialogueEdGraphNode* Node : Nodes)
	{
		if (!Node || Node->NodeId.IsNone() || NodeIds.Contains(Node->NodeId))
		{
			OutError = Node
				? FString::Printf(TEXT("Node '%s' requires a unique, non-empty NodeId."), *Node->NodeId.ToString())
				: TEXT("Dialogue contains an invalid node.");
			return false;
		}
		NodeIds.Add(Node->NodeId);
		if (Node->NodeType == ETerDialogueNodeType::Entry)
		{
			if (EntryNode)
			{
				OutError = TEXT("Dialogue graph requires exactly one Entry node.");
				return false;
			}
			EntryNode = Node;
		}
	}
	if (!EntryNode)
	{
		OutError = TEXT("Dialogue graph requires an Entry node.");
		return false;
	}

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("schemaVersion"), UTerDialogueScriptDataAsset::SupportedSchemaVersion);
	Root->SetStringField(TEXT("executionMode"), Graph->ExecutionMode == ETerDialogueExecutionMode::CinematicOnly ? TEXT("CinematicOnly") : TEXT("Dialogue"));
	Root->SetStringField(TEXT("dialogueId"), Graph->DialogueId.ToString());
	Root->SetStringField(TEXT("entryNodeId"), EntryNode->NodeId.ToString());
	const TSharedRef<FJsonObject> RootPresentation = MakeShared<FJsonObject>();
	if (Graph->StyleTag.IsValid()) RootPresentation->SetStringField(TEXT("styleTag"), Graph->StyleTag.ToString());
	if (Graph->EnterCueTag.IsValid()) RootPresentation->SetStringField(TEXT("enterCueTag"), Graph->EnterCueTag.ToString());
	if (Graph->ExitCueTag.IsValid()) RootPresentation->SetStringField(TEXT("exitCueTag"), Graph->ExitCueTag.ToString());
	Root->SetObjectField(TEXT("presentation"), RootPresentation);

	TArray<TSharedPtr<FJsonValue>> JsonNodes;
	for (UTerDialogueEdGraphNode* Node : Nodes)
	{
		const TSharedRef<FJsonObject> JsonNode = MakeShared<FJsonObject>();
		JsonNode->SetStringField(TEXT("nodeId"), Node->NodeId.ToString());
		JsonNode->SetStringField(TEXT("type"), NodeTypeToString(Node->NodeType));
		switch (Node->NodeType)
		{
		case ETerDialogueNodeType::Fork:
		case ETerDialogueNodeType::Parallel:
		{
			if (Node->ParallelLaneCount < 2 || Node->ParallelLaneCount > 16) { OutError = TEXT("Parallel groups require 2-16 lanes."); return false; }
			TArray<TSharedPtr<FJsonValue>> Lanes;
			for (int32 Index = 0; Index < Node->ParallelLaneCount; ++Index)
			{
				auto Target = MakeShared<FJsonObject>();
				if (!AddTargetField(*Node, UTerDialogueEdGraphNode::MakeParallelPinName(Index), TEXT("target"), Target, OutError)) { return false; }
				Lanes.Add(MakeShared<FJsonValueString>(Target->GetStringField(TEXT("target"))));
			}
			JsonNode->SetArrayField(TEXT("lanes"), Lanes);
			if (!AddTargetField(*Node, TEXT("JoinBoundary"), TEXT("join"), JsonNode, OutError)) { return false; }
			break;
		}
		case ETerDialogueNodeType::Join:
		case ETerDialogueNodeType::Merge:
			if (!AddTargetField(*Node, UTerDialogueEdGraphNode::NextPinName, TEXT("next"), JsonNode, OutError)) { return false; }
			break;
		case ETerDialogueNodeType::SetUIVisibility:
			JsonNode->SetBoolField(TEXT("visible"), Node->bUIVisible);
			if (!AddTargetField(*Node, UTerDialogueEdGraphNode::NextPinName, TEXT("next"), JsonNode, OutError)) return false;
			break;
		case ETerDialogueNodeType::Delay:
			if (!FMath::IsFinite(Node->DelaySeconds) || Node->DelaySeconds < 0.f)
			{ OutError = TEXT("Delay requires finite non-negative seconds."); return false; }
			JsonNode->SetNumberField(TEXT("seconds"), Node->DelaySeconds);
			if (!AddTargetField(*Node, UTerDialogueEdGraphNode::NextPinName, TEXT("next"), JsonNode, OutError)) return false;
			break;
		case ETerDialogueNodeType::Entry:
			if (!AddTargetField(*Node, UTerDialogueEdGraphNode::NextPinName, TEXT("next"), JsonNode, OutError)) return false;
			break;
		case ETerDialogueNodeType::Line:
		{
			if (!FNKMLocalizationValidator::IsValidTextKey(Node->TextId.ToString()))
			{
				OutError = FString::Printf(TEXT("Line '%s' TextId must be an ASCII segmented identifier. Use Migrate Legacy Keys for old generated GUIDs."), *Node->NodeId.ToString());
				return false;
			}
			if (Node->SpeakerId.IsNone() || Node->TextId.IsNone() || Node->SourceText.IsEmpty())
			{
				OutError = FString::Printf(TEXT("Line '%s' requires speaker, text identity, and source."), *Node->NodeId.ToString());
				return false;
			}
			JsonNode->SetStringField(TEXT("speakerId"), Node->SpeakerId.ToString());
			const TSharedRef<FJsonObject> Text = MakeShared<FJsonObject>();
			Text->SetStringField(TEXT("textId"), Node->TextId.ToString());
			Text->SetStringField(TEXT("source"), Node->SourceText);
			if (!AddFormatBindings(Node->FormatBindings, Text, OutError))
			{
				OutError = FString::Printf(TEXT("Line '%s': %s"), *Node->NodeId.ToString(), *OutError);
				return false;
			}
			JsonNode->SetObjectField(TEXT("text"), Text);
			const TSharedRef<FJsonObject> Presentation = MakeShared<FJsonObject>();
			if (Node->EmotionTag.IsValid()) Presentation->SetStringField(TEXT("emotion"), Node->EmotionTag.ToString());
			if (Node->PresentationCueTag.IsValid())
			{
				Presentation->SetStringField(TEXT("presentationCue"), Node->PresentationCueTag.ToString());
			}
			if (Node->EnterMotionTag.IsValid())
			{
				Presentation->SetStringField(TEXT("enterMotion"), Node->EnterMotionTag.ToString());
			}
			Presentation->SetStringField(TEXT("textFormat"),
				Node->TextFormat == ETerDialogueEditorTextFormat::RichText ? TEXT("RichText") : TEXT("Plain"));
			JsonNode->SetObjectField(TEXT("presentation"), Presentation);
			JsonNode->SetStringField(TEXT("advancePolicy"),
				Node->AdvancePolicy == ETerDialogueAdvancePolicy::Timed ? TEXT("Timed") : TEXT("Manual"));
			if (Node->bContinueImmediately)
			{
				JsonNode->SetBoolField(TEXT("continueImmediately"), true);
			}
			if (Node->VoiceAsset.IsValid())
			{
				JsonNode->SetStringField(TEXT("voiceAsset"), Node->VoiceAsset.ToString());
			}
			if (Node->MinimumDisplaySeconds > 0.0f)
			{
				JsonNode->SetNumberField(TEXT("minimumDisplaySeconds"), Node->MinimumDisplaySeconds);
			}
			if (!AddTargetField(*Node, UTerDialogueEdGraphNode::NextPinName, TEXT("next"), JsonNode, OutError)) return false;
			break;
		}
		case ETerDialogueNodeType::Branch:
		{
			if (Node->BranchCases.IsEmpty())
			{
				OutError = FString::Printf(TEXT("Branch '%s' requires at least one case."), *Node->NodeId.ToString());
				return false;
			}
			TSet<FName> CaseIds;
			TArray<TSharedPtr<FJsonValue>> JsonCases;
			for (const FTerDialogueEditorBranchCase& BranchCase : Node->BranchCases)
			{
				if (BranchCase.CaseId.IsNone() || CaseIds.Contains(BranchCase.CaseId))
				{
					OutError = FString::Printf(TEXT("Branch '%s' requires unique CaseIds."), *Node->NodeId.ToString());
					return false;
				}
				CaseIds.Add(BranchCase.CaseId);
				const TSharedRef<FJsonObject> JsonCase = MakeShared<FJsonObject>();
				JsonCase->SetStringField(TEXT("caseId"), BranchCase.CaseId.ToString());
				const TSharedRef<FJsonObject> Condition = MakeShared<FJsonObject>();
				Condition->SetStringField(TEXT("source"), BranchCase.ConditionSource == ETerDialogueConditionSource::DialogueContextTags
					? TEXT("DialogueContextTags") : TEXT("TargetPlayerASC"));
				Condition->SetBoolField(TEXT("negate"), BranchCase.bNegate);
				if (BranchCase.ConditionSource == ETerDialogueConditionSource::ActionResult)
				{
					Condition->SetStringField(TEXT("source"), TEXT("ActionResult"));
					Condition->SetStringField(TEXT("type"), TEXT("ActionResult"));
					Condition->SetObjectField(TEXT("result"), TerDialogueActionResults::ExportPredicate(BranchCase.Result));
				}
				else if (BranchCase.ConditionType == ETerDialogueEditorConditionType::GameplayTag)
				{
					if (!BranchCase.ConditionTag.IsValid())
					{
						OutError = FString::Printf(TEXT("Branch '%s' case '%s' requires a condition tag."),
							*Node->NodeId.ToString(), *BranchCase.CaseId.ToString());
						return false;
					}
					Condition->SetStringField(TEXT("type"), TEXT("GameplayTag"));
					Condition->SetStringField(TEXT("tag"), BranchCase.ConditionTag.ToString());
				}
				else
				{
					if (BranchCase.AllTags.IsEmpty() && BranchCase.AnyTags.IsEmpty() && BranchCase.NoneTags.IsEmpty())
					{
						OutError = FString::Printf(TEXT("Branch '%s' query case '%s' requires at least one tag."),
							*Node->NodeId.ToString(), *BranchCase.CaseId.ToString());
						return false;
					}
					Condition->SetStringField(TEXT("type"), TEXT("GameplayTagQuery"));
					const TSharedRef<FJsonObject> Query = MakeShared<FJsonObject>();
					auto AddTagArray = [&Query](const TCHAR* Field, const FGameplayTagContainer& Tags)
					{
						if (Tags.IsEmpty())
						{
							return;
						}
						TArray<TSharedPtr<FJsonValue>> Values;
						for (const FGameplayTag Tag : Tags)
						{
							Values.Add(MakeShared<FJsonValueString>(Tag.ToString()));
						}
						Query->SetArrayField(Field, Values);
					};
					AddTagArray(TEXT("all"), BranchCase.AllTags);
					AddTagArray(TEXT("any"), BranchCase.AnyTags);
					AddTagArray(TEXT("none"), BranchCase.NoneTags);
					Condition->SetObjectField(TEXT("query"), Query);
				}
				JsonCase->SetObjectField(TEXT("condition"), Condition);
				if (!AddTargetField(*Node, UTerDialogueEdGraphNode::MakeCasePinName(BranchCase.CaseId),
					TEXT("target"), JsonCase, OutError)) return false;
				JsonCases.Add(MakeShared<FJsonValueObject>(JsonCase));
			}
			JsonNode->SetArrayField(TEXT("cases"), JsonCases);
			if (!AddTargetField(*Node, UTerDialogueEdGraphNode::DefaultPinName,
				TEXT("default"), JsonNode, OutError)) return false;
			break;
		}
		case ETerDialogueNodeType::Choice:
		{
			if (Node->Choices.Num() < 2)
			{
				OutError = FString::Printf(TEXT("Choice '%s' requires at least two options."), *Node->NodeId.ToString());
				return false;
			}
			TSet<FName> ChoiceIds;
			TArray<TSharedPtr<FJsonValue>> JsonChoices;
			for (const FTerDialogueEditorChoice& Choice : Node->Choices)
			{
				if (!FNKMLocalizationValidator::IsValidTextKey(Choice.TextId.ToString()))
				{
					OutError = FString::Printf(TEXT("Choice '%s' TextId must be an ASCII segmented identifier. Use Migrate Legacy Keys for old generated keys."), *Choice.ChoiceId.ToString());
					return false;
				}
				if (Choice.ChoiceId.IsNone() || Choice.TextId.IsNone() || Choice.SourceText.IsEmpty()
					|| ChoiceIds.Contains(Choice.ChoiceId))
				{
					OutError = FString::Printf(TEXT("Choice '%s' requires unique option ids and non-empty localized text."), *Node->NodeId.ToString());
					return false;
				}
				ChoiceIds.Add(Choice.ChoiceId);
				const TSharedRef<FJsonObject> JsonChoice = MakeShared<FJsonObject>();
				JsonChoice->SetStringField(TEXT("choiceId"), Choice.ChoiceId.ToString());
				const TSharedRef<FJsonObject> Text = MakeShared<FJsonObject>();
				Text->SetStringField(TEXT("textId"), Choice.TextId.ToString());
				Text->SetStringField(TEXT("source"), Choice.SourceText);
				if (!AddFormatBindings(Choice.FormatBindings, Text, OutError))
				{
					OutError = FString::Printf(
						TEXT("Choice '%s' option '%s': %s"),
						*Node->NodeId.ToString(), *Choice.ChoiceId.ToString(), *OutError);
					return false;
				}
				JsonChoice->SetObjectField(TEXT("text"), Text);
				if (!AddTargetField(*Node, UTerDialogueEdGraphNode::MakeChoicePinName(Choice.ChoiceId),
					TEXT("target"), JsonChoice, OutError)) return false;
				JsonChoices.Add(MakeShared<FJsonValueObject>(JsonChoice));
			}
			JsonNode->SetArrayField(TEXT("choices"), JsonChoices);
			break;
		}
		case ETerDialogueNodeType::Jump:
			if (!AddTargetField(*Node, UTerDialogueEdGraphNode::TargetPinName, TEXT("target"), JsonNode, OutError)) return false;
			break;
		case ETerDialogueNodeType::Action:
		{
			if (Node->ActionId.IsNone() && !Node->ActionTag.IsValid())
			{
				OutError = FString::Printf(TEXT("Action '%s' requires an ActionId."), *Node->NodeId.ToString());
				return false;
			}
			JsonNode->SetStringField(TEXT("actionId"), Node->ActionId.ToString());
			if (!Node->ResultKey.IsNone()) { JsonNode->SetStringField(TEXT("resultKey"), Node->ResultKey.ToString()); }
			if (!Node->ExecutionFailureTarget.IsNone()) { JsonNode->SetStringField(TEXT("executionFailureTarget"), Node->ExecutionFailureTarget.ToString()); }
			JsonNode->SetBoolField(TEXT("allowSkip"), Node->bAllowActionSkip);
			JsonNode->SetBoolField(TEXT("skipFireAndForget"), Node->bSkipFireAndForget);
			if (Node->ActionTag.IsValid())
			{
				JsonNode->SetStringField(TEXT("actionTag"), Node->ActionTag.ToString());
				JsonNode->SetStringField(TEXT("waitPolicy"), Node->ActionWaitPolicy == ETerDialogueActionWaitPolicy::WaitForCompletion
					? TEXT("WaitForCompletion") : TEXT("FireAndForget"));
				JsonNode->SetNumberField(TEXT("timeoutSeconds"), Node->ActionTimeoutSeconds);
			}
			if (Node->ActionPayload.IsValid() || Node->ActionPayloadVersion != 0)
			{
				TSharedPtr<FJsonObject> Payload;
				FText PayloadError;
				if (!TerDialogueActionPayload::Export(Node->ActionTag, Node->ActionPayloadVersion, Node->ActionPayload, Payload, PayloadError))
				{ OutError = PayloadError.ToString(); return false; }
				JsonNode->SetNumberField(TEXT("payloadVersion"), Node->ActionPayloadVersion);
				JsonNode->SetObjectField(TEXT("payload"), Payload);
			}
			if (!Node->ActionParameters.IsEmpty())
			{
				const TSharedRef<FJsonObject> Parameters = MakeShared<FJsonObject>();
				TArray<FName> ParameterNames;
				Node->ActionParameters.GetKeys(ParameterNames);
				ParameterNames.Sort(FNameLexicalLess());
				for (const FName ParameterName : ParameterNames)
				{
					if (!ParameterName.IsNone())
					{
						Parameters->SetStringField(
							ParameterName.ToString(),
							Node->ActionParameters.FindChecked(ParameterName).ToString());
					}
				}
				JsonNode->SetObjectField(TEXT("parameters"), Parameters);
			}
			if (!AddTargetField(*Node, UTerDialogueEdGraphNode::NextPinName, TEXT("next"), JsonNode, OutError)) return false;
			break;
		}
		case ETerDialogueNodeType::SubDialogue:
			if (!Node->SubDialogueResultExports.IsEmpty())
			{
				auto Exports = MakeShared<FJsonObject>();
				for (const auto& Pair : Node->SubDialogueResultExports) { Exports->SetStringField(Pair.Key.ToString(), Pair.Value.ToString()); }
				JsonNode->SetObjectField(TEXT("resultExports"), Exports);
			}
			if (!Node->SubDialogueAsset.IsValid())
			{
				OutError = FString::Printf(TEXT("SubDialogue '%s' requires an asset."), *Node->NodeId.ToString());
				return false;
			}
			JsonNode->SetStringField(TEXT("asset"), Node->SubDialogueAsset.ToString());
			if (!AddTargetField(*Node, UTerDialogueEdGraphNode::NextPinName, TEXT("next"), JsonNode, OutError)) return false;
			break;
		case ETerDialogueNodeType::Return:
		case ETerDialogueNodeType::End:
			break;
		}
		JsonNodes.Add(MakeShared<FJsonValueObject>(JsonNode));
	}
	Root->SetArrayField(TEXT("nodes"), JsonNodes);

	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&OutJson);
	if (!FJsonSerializer::Serialize(Root, Writer))
	{
		OutError = TEXT("Failed to serialize Dialogue JSON.");
		return false;
	}
	return true;
}

bool STerDialogueGraphEditor::LoadLayout(const FString& SourcePath, FString& OutWarning)
{
	OutWarning.Reset();
	if (!Graph.IsValid())
	{
		return true;
	}

	const FString LayoutPath = GetLayoutPath(SourcePath);
	if (!IFileManager::Get().FileExists(*LayoutPath))
	{
		return true;
	}

	FString LayoutText;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(LayoutText, *LayoutPath)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(LayoutText), Root)
		|| !Root.IsValid())
	{
		OutWarning = TEXT("layout sidecar is invalid and was ignored");
		return false;
	}

	double LayoutVersion = 0.0;
	FString DialogueId;
	const TArray<TSharedPtr<FJsonValue>>* LayoutNodes = nullptr;
	if (!Root->TryGetNumberField(TEXT("layoutVersion"), LayoutVersion)
		|| static_cast<int32>(LayoutVersion) != 1
		|| !Root->TryGetStringField(TEXT("dialogueId"), DialogueId)
		|| FName(*DialogueId) != Graph->DialogueId
		|| !Root->TryGetArrayField(TEXT("nodes"), LayoutNodes))
	{
		OutWarning = TEXT("layout sidecar does not match this Dialogue and was ignored");
		return false;
	}

	TMap<FName, UTerDialogueEdGraphNode*> NodesById;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(RawNode))
		{
			NodesById.Add(Node->NodeId, Node);
		}
	}

	for (const TSharedPtr<FJsonValue>& Value : *LayoutNodes)
	{
		const TSharedPtr<FJsonObject> LayoutNode = Value.IsValid() ? Value->AsObject() : nullptr;
		FString NodeId;
		double X = 0.0;
		double Y = 0.0;
		if (LayoutNode.IsValid()
			&& LayoutNode->TryGetStringField(TEXT("nodeId"), NodeId)
			&& LayoutNode->TryGetNumberField(TEXT("x"), X)
			&& LayoutNode->TryGetNumberField(TEXT("y"), Y))
		{
			if (UTerDialogueEdGraphNode* const* Node = NodesById.Find(FName(*NodeId)))
			{
				(*Node)->NodePosX = FMath::RoundToInt(X);
				(*Node)->NodePosY = FMath::RoundToInt(Y);
			}
		}
	}
	return true;
}

bool STerDialogueGraphEditor::SaveLayout(FString& OutError) const
{
	if (!Graph.IsValid() || !CurrentSource.IsValid())
	{
		OutError = TEXT("No Dialogue graph is open.");
		return false;
	}

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("layoutVersion"), 1);
	Root->SetStringField(TEXT("dialogueId"), Graph->DialogueId.ToString());

	TArray<UTerDialogueEdGraphNode*> Nodes;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(RawNode))
		{
			Nodes.Add(Node);
		}
	}
	Nodes.Sort([](const UTerDialogueEdGraphNode& A, const UTerDialogueEdGraphNode& B)
	{
		return A.NodeId.LexicalLess(B.NodeId);
	});

	TArray<TSharedPtr<FJsonValue>> LayoutNodes;
	for (const UTerDialogueEdGraphNode* Node : Nodes)
	{
		const TSharedRef<FJsonObject> LayoutNode = MakeShared<FJsonObject>();
		LayoutNode->SetStringField(TEXT("nodeId"), Node->NodeId.ToString());
		LayoutNode->SetNumberField(TEXT("x"), Node->NodePosX);
		LayoutNode->SetNumberField(TEXT("y"), Node->NodePosY);
		LayoutNodes.Add(MakeShared<FJsonValueObject>(LayoutNode));
	}
	Root->SetArrayField(TEXT("nodes"), LayoutNodes);

	FString LayoutText;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&LayoutText);
	if (!FJsonSerializer::Serialize(Root, Writer))
	{
		OutError = TEXT("Failed to serialize Dialogue layout metadata.");
		return false;
	}

	const FString LayoutPath = GetLayoutPath(CurrentSource->Path);
	const FString TemporaryPath = LayoutPath + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(
		LayoutText, *TemporaryPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("Failed to write '%s'."), *TemporaryPath);
		return false;
	}
	if (!IFileManager::Get().Move(*LayoutPath, *TemporaryPath, true, true))
	{
		IFileManager::Get().Delete(*TemporaryPath);
		OutError = FString::Printf(TEXT("Failed to replace '%s'."), *LayoutPath);
		return false;
	}
	return true;
}

FString STerDialogueGraphEditor::GetLayoutPath(const FString& SourcePath) const
{
	return FPaths::ChangeExtension(SourcePath, TEXT("layout.json"));
}

bool STerDialogueGraphEditor::ConfirmSaveOrDiscard(const FText& ActionText)
{
	UpdateDirtyState();
	if (!IsDirty())
	{
		return true;
	}

	const EAppReturnType::Type Response = FMessageDialog::Open(
		EAppMsgType::YesNoCancel,
		FText::Format(
			LOCTEXT("SaveBeforeAction", "The current Dialogue has unsaved changes. Save before {0}?"),
			ActionText));
	if (Response == EAppReturnType::Cancel)
	{
		return false;
	}
	if (Response == EAppReturnType::No)
	{
		return true;
	}

	FString Error;
	if (SaveCurrentSource(Error))
	{
		return true;
	}
	FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Error));
	return false;
}

void STerDialogueGraphEditor::CaptureSavedState(const FString& SourceText)
{
	FString Error;
	if (!BuildJson(SavedSemanticJson, Error))
	{
		SavedSemanticJson.Reset();
	}

	SavedLayoutPositions.Reset();
	if (Graph.IsValid())
	{
		for (UEdGraphNode* RawNode : Graph->Nodes)
		{
			if (const UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(RawNode))
			{
				SavedLayoutPositions.Add(Node->NodeId, FIntPoint(Node->NodePosX, Node->NodePosY));
			}
		}
	}
	LastObservedSourceText = SourceText;
	bSemanticDirty = false;
	bLayoutDirty = false;
}

void STerDialogueGraphEditor::UpdateDirtyState()
{
	if (!Graph.IsValid())
	{
		bSemanticDirty = false;
		bLayoutDirty = false;
		return;
	}

	FString CurrentJson;
	FString Error;
	bSemanticDirty = !BuildJson(CurrentJson, Error) || CurrentJson != SavedSemanticJson;

	TMap<FName, FIntPoint> CurrentLayout;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (const UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(RawNode))
		{
			CurrentLayout.Add(Node->NodeId, FIntPoint(Node->NodePosX, Node->NodePosY));
		}
	}
	bLayoutDirty = CurrentLayout.OrderIndependentCompareEqual(SavedLayoutPositions) == false;
}

void STerDialogueGraphEditor::StartWatchingCurrentSource()
{
	StopWatchingCurrentSource();
	if (!CurrentSource.IsValid())
	{
		return;
	}

	WatchedDirectory = FPaths::GetPath(CurrentSource->Path);
	IDirectoryWatcher* DirectoryWatcher =
		FModuleManager::LoadModuleChecked<FDirectoryWatcherModule>(TEXT("DirectoryWatcher")).Get();
	if (!DirectoryWatcher
		|| !DirectoryWatcher->RegisterDirectoryChangedCallback_Handle(
			WatchedDirectory,
			IDirectoryWatcher::FDirectoryChanged::CreateSP(
				this, &STerDialogueGraphEditor::HandleDirectoryChanged),
			DirectoryWatcherHandle))
	{
		WatchedDirectory.Reset();
		DirectoryWatcherHandle.Reset();
		SetStatus(TEXT("Dialogue opened, but external source watching is unavailable."), true);
	}
}

void STerDialogueGraphEditor::StopWatchingCurrentSource()
{
	if (DirectoryWatcherHandle.IsValid() && !WatchedDirectory.IsEmpty())
	{
		if (FDirectoryWatcherModule* Module =
			FModuleManager::GetModulePtr<FDirectoryWatcherModule>(TEXT("DirectoryWatcher")))
		{
			if (IDirectoryWatcher* DirectoryWatcher = Module->Get())
			{
				DirectoryWatcher->UnregisterDirectoryChangedCallback_Handle(
					WatchedDirectory, DirectoryWatcherHandle);
			}
		}
	}
	DirectoryWatcherHandle.Reset();
	WatchedDirectory.Reset();
	bExternalCheckPending = false;
}

void STerDialogueGraphEditor::HandleDirectoryChanged(const TArray<FFileChangeData>& FileChanges)
{
	if (!CurrentSource.IsValid())
	{
		return;
	}
	for (const FFileChangeData& Change : FileChanges)
	{
		if (FPaths::IsSamePath(Change.Filename, CurrentSource->Path))
		{
			bExternalCheckPending = true;
			ExternalChangeDetectedAt = FPlatformTime::Seconds();
			break;
		}
	}
}

void STerDialogueGraphEditor::ProcessExternalSourceChange()
{
	if (!CurrentSource.IsValid())
	{
		return;
	}

	FString DiskSourceText;
	if (!FFileHelper::LoadFileToString(DiskSourceText, *CurrentSource->Path))
	{
		bExternalChangePending = true;
		SetStatus(TEXT("The open Dialogue JSON was removed or is temporarily unavailable."), true);
		return;
	}
	if (DiskSourceText == LastObservedSourceText)
	{
		return;
	}

	UpdateDirtyState();
	if (IsDirty())
	{
		bExternalChangePending = true;
		SetStatus(TEXT("External JSON change detected. Reload to discard local edits, or Save to overwrite it."), true);
		return;
	}

	FString Error;
	if (!LoadGraphFromSource(*CurrentSource, Error))
	{
		bExternalChangePending = true;
		SetStatus(FString::Printf(TEXT("External JSON changed but could not be reloaded: %s"), *Error), true);
		return;
	}
	RebuildGraphWidget();
	CaptureSavedState(DiskSourceText);
	bExternalChangePending = false;
	SetStatus(FString::Printf(TEXT("Reloaded external changes from %s."),
		*FPaths::GetCleanFilename(CurrentSource->Path)));
}

bool STerDialogueGraphEditor::CompileDialogueSources(const bool bAllSources, FString& OutError)
{
	FNKMLocalizationPublishTransaction Publication;
	TArray<FTerDialogueCompileOutput> Outputs;
	if (bAllSources)
	{
		if (!FTerDialogueCompiler::CompileRuleSet(RuleSet, Outputs, OutError, &Publication))
		{
			return false;
		}
	}
	else
	{
		if (!CurrentSource.IsValid())
		{
			OutError = TEXT("Open a Dialogue source before compiling it.");
			return false;
		}
		FTerDialogueCompileOutput& Output = Outputs.AddDefaulted_GetRef();
		if (!FTerDialogueCompiler::CompileSource(
			RuleSet, CurrentSource->RuleIndex, CurrentSource->Path, Output, OutError, &Publication))
		{
			return false;
		}
	}
	if (!FTerDialogueLocalizationAdapter::Sync(RuleSet, Outputs, true, OutError, &Publication)) { return false; }
	return Publication.Commit(&OutError);
}

const FTerDialogueRule* STerDialogueGraphEditor::GetCurrentRule() const
{
	return CurrentSource.IsValid() && RuleSet.Rules.IsValidIndex(CurrentSource->RuleIndex)
		? &RuleSet.Rules[CurrentSource->RuleIndex]
		: nullptr;
}

void STerDialogueGraphEditor::SetStatus(const FString& Message, const bool bError)
{
	StatusMessage = Message;
	bStatusError = bError;
}

FText STerDialogueGraphEditor::GetStatusText() const
{
	FString DisplayStatus = StatusMessage;
	if (bExternalChangePending)
	{
		DisplayStatus = TEXT("[External change] ") + DisplayStatus;
	}
	if (IsDirty())
	{
		DisplayStatus = TEXT("* ") + DisplayStatus;
	}
	return FText::FromString(DisplayStatus);
}

FSlateColor STerDialogueGraphEditor::GetStatusColor() const
{
	return bStatusError ? FSlateColor(FLinearColor(0.9f, 0.15f, 0.12f)) : FSlateColor::UseForeground();
}

bool STerDialogueGraphEditor::RebuildLocalizationIndex()
{
	FNKMLocalizationResult Result;
	bLocalizationIndexValid = FNKMLocalizationTextIndexBuilder::Build(LocalizationIndex, Result);
	CultureOptions.Reset();
	for (const FString& Culture : GetDefault<UNKMLocalizationSettings>()->SupportedCultures)
	{
		CultureOptions.Add(MakeShared<FString>(Culture));
	}

	const FString PreviousCulture = SelectedCulture.IsValid() ? *SelectedCulture : FString();
	SelectedCulture.Reset();
	for (const TSharedPtr<FString>& Option : CultureOptions)
	{
		if (*Option == PreviousCulture)
		{
			SelectedCulture = Option;
			break;
		}
	}
	if (!SelectedCulture.IsValid())
	{
		const TSharedPtr<FString>* FirstTranslationCulture = CultureOptions.FindByPredicate(
			[this](const TSharedPtr<FString>& Option)
			{
				return Option.IsValid()
					&& *Option != GetDefault<UNKMLocalizationSettings>()->NativeCulture;
			});
		SelectedCulture = FirstTranslationCulture
			? *FirstTranslationCulture
			: (CultureOptions.IsEmpty() ? nullptr : CultureOptions[0]);
	}
	if (CultureComboBox.IsValid())
	{
		CultureComboBox->RefreshOptions();
		CultureComboBox->SetSelectedItem(SelectedCulture);
	}

	if (!bLocalizationIndexValid)
	{
		TranslationSummary = Result.Diagnostics.IsEmpty()
			? TEXT("Localization index is unavailable.")
			: FString::Printf(TEXT("Localization index error: %s"), *Result.Diagnostics[0].Message);
	}
	RefreshTranslationStatus();
	return bLocalizationIndexValid;
}

void STerDialogueGraphEditor::RefreshTranslationStatus(const bool bNotifyGraph)
{
	UTerDialogueEdGraphNode::ClearLocalizationStatus();
	TranslationIssueNodes.Reset();
	CurrentTranslationIssueIndex = INDEX_NONE;
	if (!Graph.IsValid())
	{
		if (bLocalizationIndexValid)
		{
			TranslationSummary = TEXT("Open a Dialogue source to inspect node translations.");
		}
		return;
	}
	if (!SelectedCulture.IsValid())
	{
		return;
	}

	TArray<UTerDialogueEdGraphNode*> LocalizedNodes;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(RawNode);
			Node && (Node->NodeType == ETerDialogueNodeType::Line || Node->NodeType == ETerDialogueNodeType::Choice))
		{
			LocalizedNodes.Add(Node);
		}
	}
	LocalizedNodes.Sort([](const UTerDialogueEdGraphNode& A, const UTerDialogueEdGraphNode& B)
	{
		return A.SourceOrder < B.SourceOrder;
	});

	int32 CompleteCount = 0;
	int32 TextCount = 0;
	int32 AttentionTextCount = 0;
	for (UTerDialogueEdGraphNode* Node : LocalizedNodes)
	{
		TArray<FTerDialogueTranslationStatus> Statuses;
		if (Node->NodeType == ETerDialogueNodeType::Line)
		{
			Statuses.Add(bLocalizationIndexValid
				? FTerDialogueTranslationStatusResolver::Resolve(LocalizationIndex,
					GetCurrentRule() ? GetCurrentRule()->LocalizationDomain : NAME_None,
					Node->TextId, Node->SourceText, *SelectedCulture)
				: FTerDialogueTranslationStatus{ETerDialogueTranslationStatus::NotIndexed, TEXT("index unavailable"), FString()});
		}
		else
		{
			for (const FTerDialogueEditorChoice& Choice : Node->Choices)
			{
				Statuses.Add(bLocalizationIndexValid
					? FTerDialogueTranslationStatusResolver::Resolve(LocalizationIndex,
						GetCurrentRule() ? GetCurrentRule()->LocalizationDomain : NAME_None,
						Choice.TextId, Choice.SourceText, *SelectedCulture)
					: FTerDialogueTranslationStatus{ETerDialogueTranslationStatus::NotIndexed, TEXT("index unavailable"), FString()});
			}
		}

		const FTerDialogueTranslationStatus* FirstIssue = Statuses.FindByPredicate(
			[](const FTerDialogueTranslationStatus& Status) { return Status.NeedsAttention(); });
		if (Statuses.IsEmpty())
		{
			continue;
		}
		int32 IssueCount = 0;
		for (const FTerDialogueTranslationStatus& Status : Statuses)
		{
			IssueCount += Status.NeedsAttention() ? 1 : 0;
		}
		TextCount += Statuses.Num();
		CompleteCount += Statuses.Num() - IssueCount;
		AttentionTextCount += IssueCount;
		const FTerDialogueTranslationStatus& DisplayStatus = FirstIssue ? *FirstIssue : Statuses[0];
		UTerDialogueEdGraphNode::SetLocalizationStatus(
			Node,
			Node->NodeType == ETerDialogueNodeType::Choice
				? FString::Printf(TEXT("%s: %d/%d options complete"), **SelectedCulture,
					Statuses.Num() - IssueCount, Statuses.Num())
				: FString::Printf(TEXT("%s: %s"), **SelectedCulture, *DisplayStatus.Label),
			TranslationStatusColor(DisplayStatus.State));
		if (FirstIssue)
		{
			TranslationIssueNodes.Add(Node);
		}
	}
	TranslationSummary = bLocalizationIndexValid
		? FString::Printf(
			TEXT("%s: %d/%d complete, %d need attention. Node colors show per-line status."),
			**SelectedCulture,
			CompleteCount,
			TextCount,
			AttentionTextCount)
		: FString::Printf(
			TEXT("%s: localization index unavailable; %d nodes need attention."),
			**SelectedCulture,
			TranslationIssueNodes.Num());

	if (bNotifyGraph && GraphEditor.IsValid())
	{
		TGuardValue<bool> Guard(bUpdatingTranslationStatus, true);
		GraphEditor->NotifyGraphChanged();
	}
}

FText STerDialogueGraphEditor::GetSelectedCultureText() const
{
	return FText::FromString(SelectedCulture.IsValid() ? *SelectedCulture : TEXT("No cultures"));
}

FText STerDialogueGraphEditor::GetTranslationSummaryText() const
{
	return FText::FromString(TranslationSummary);
}

TSharedRef<SWidget> STerDialogueGraphEditor::GenerateCultureOption(TSharedPtr<FString> Item) const
{
	return SNew(STextBlock).Text(FText::FromString(Item.IsValid() ? *Item : FString()));
}

void STerDialogueGraphEditor::HandleCultureChanged(
	TSharedPtr<FString> Item,
	const ESelectInfo::Type SelectInfo)
{
	SelectedCulture = Item;
	RefreshTranslationStatus();
}

FReply STerDialogueGraphEditor::HandleRefreshTranslationsClicked()
{
	RebuildLocalizationIndex();
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleNextTranslationIssueClicked()
{
	TranslationIssueNodes.RemoveAll([](const TWeakObjectPtr<UTerDialogueEdGraphNode>& Node)
	{
		return !Node.IsValid();
	});
	if (!GraphEditor.IsValid() || TranslationIssueNodes.IsEmpty())
	{
		return FReply::Handled();
	}
	CurrentTranslationIssueIndex = (CurrentTranslationIssueIndex + 1) % TranslationIssueNodes.Num();
	if (UTerDialogueEdGraphNode* Node = TranslationIssueNodes[CurrentTranslationIssueIndex].Get())
	{
		GraphEditor->JumpToNode(Node, false, true);
	}
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleFindNodeClicked()
{
	if (!Graph.IsValid() || !GraphEditor.IsValid() || !NodeSearchBox.IsValid())
	{
		return FReply::Handled();
	}
	const FString Query = NodeSearchBox->GetText().ToString().TrimStartAndEnd();
	if (Query.IsEmpty())
	{
		return FReply::Handled();
	}
	TArray<UTerDialogueEdGraphNode*> Nodes;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(RawNode))
		{
			Nodes.Add(Node);
		}
	}
	Nodes.Sort([](const UTerDialogueEdGraphNode& Left, const UTerDialogueEdGraphNode& Right)
	{
		return Left.SourceOrder < Right.SourceOrder;
	});
	auto Matches = [&Query](const UTerDialogueEdGraphNode& Node)
	{
		FString Searchable = FString::Printf(TEXT("%s %s %s %s %s %s"),
			*Node.NodeId.ToString(), *Node.SpeakerId.ToString(), *Node.TextId.ToString(), *Node.SourceText,
			*Node.ActionId.ToString(), *Node.SubDialogueAsset.ToString());
		for (const FTerDialogueEditorChoice& Choice : Node.Choices)
		{
			Searchable += FString::Printf(TEXT(" %s %s %s"),
				*Choice.ChoiceId.ToString(), *Choice.TextId.ToString(), *Choice.SourceText);
		}
		return Searchable.Contains(Query, ESearchCase::IgnoreCase);
	};
	for (int32 Offset = 1; Offset <= Nodes.Num(); ++Offset)
	{
		const int32 Index = (LastSearchMatchIndex + Offset + Nodes.Num()) % Nodes.Num();
		if (Matches(*Nodes[Index]))
		{
			LastSearchMatchIndex = Index;
			GraphEditor->ClearSelectionSet();
			GraphEditor->SetNodeSelection(Nodes[Index], true);
			GraphEditor->JumpToNode(Nodes[Index], false, true);
			SetStatus(FString::Printf(TEXT("Found %s."), *Nodes[Index]->NodeId.ToString()));
			return FReply::Handled();
		}
	}
	SetStatus(FString::Printf(TEXT("No Dialogue node matches '%s'."), *Query), true);
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandlePreviewPathClicked()
{
	if (!Graph.IsValid())
	{
		return FReply::Handled();
	}
	UTerDialogueEdGraphNode* Current = nullptr;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		UTerDialogueEdGraphNode* Candidate = Cast<UTerDialogueEdGraphNode>(RawNode);
		if (Candidate && Candidate->NodeType == ETerDialogueNodeType::Entry)
		{
			Current = Candidate;
			break;
		}
	}
	TArray<FString> Trace;
	TMap<FName, int32> VisitCounts;
	const int32 MaxSteps = FMath::Max(8, Graph->Nodes.Num() * 4);
	for (int32 Step = 0; Current && Step < MaxSteps; ++Step)
	{
		const int32 Visits = ++VisitCounts.FindOrAdd(Current->NodeId);
		Trace.Add(FString::Printf(TEXT("%02d  %s  [%s]%s"), Step + 1,
			*Current->NodeId.ToString(), *NodeTypeToString(Current->NodeType),
			Current->SourceText.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("  %s"), *Current->SourceText)));
		if (Visits > 2)
		{
			Trace.Add(TEXT("STOP: cycle guard reached this node three times."));
			break;
		}
		switch (Current->NodeType)
		{
		case ETerDialogueNodeType::Entry:
		case ETerDialogueNodeType::Line:
		case ETerDialogueNodeType::Action:
		case ETerDialogueNodeType::SubDialogue:
		case ETerDialogueNodeType::Delay:
		case ETerDialogueNodeType::SetUIVisibility:
		case ETerDialogueNodeType::Join:
		case ETerDialogueNodeType::Merge:
			Current = GetLinkedTarget(*Current, UTerDialogueEdGraphNode::NextPinName);
			break;
		case ETerDialogueNodeType::Fork:
		case ETerDialogueNodeType::Parallel:
			Trace.Add(TEXT("     previewing first concurrent lane only; use runtime tests for join timing"));
			Current = GetLinkedTarget(*Current, UTerDialogueEdGraphNode::MakeParallelPinName(0));
			break;
		case ETerDialogueNodeType::Jump:
			Current = GetLinkedTarget(*Current, UTerDialogueEdGraphNode::TargetPinName);
			break;
		case ETerDialogueNodeType::Branch:
			Trace.Add(TEXT("     using DEFAULT branch for preview"));
			Current = GetLinkedTarget(*Current, UTerDialogueEdGraphNode::DefaultPinName);
			break;
		case ETerDialogueNodeType::Choice:
			if (!Current->Choices.IsEmpty())
			{
				Trace.Add(FString::Printf(TEXT("     choosing first option: %s"), *Current->Choices[0].ChoiceId.ToString()));
				Current = GetLinkedTarget(*Current, UTerDialogueEdGraphNode::MakeChoicePinName(Current->Choices[0].ChoiceId));
			}
			else
			{
				Current = nullptr;
			}
			break;
		case ETerDialogueNodeType::Return:
			Trace.Add(TEXT("RETURN: caller would resume after the SubDialogue node."));
			Current = nullptr;
			break;
		case ETerDialogueNodeType::End:
			Trace.Add(TEXT("END"));
			Current = nullptr;
			break;
		}
	}
	if (Current)
	{
		Trace.Add(TEXT("STOP: maximum preview step count reached."));
	}
	FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(FString::Join(Trace, LINE_TERMINATOR)));
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleOpenLocalizationClicked()
{
	FName TextId;
	if (GraphEditor.IsValid())
	{
		for (UObject* Object : GraphEditor->GetSelectedNodes())
		{
			if (const UTerDialogueEdGraphNode* Node = Cast<UTerDialogueEdGraphNode>(Object))
			{
				TextId = Node->NodeType == ETerDialogueNodeType::Line
					? Node->TextId
					: (Node->NodeType == ETerDialogueNodeType::Choice && !Node->Choices.IsEmpty()
						? Node->Choices[0].TextId : NAME_None);
				if (!TextId.IsNone())
				{
					break;
				}
			}
		}
	}
	if (!TextId.IsNone() && GetCurrentRule())
	{
		const FString Reference = FString::Printf(TEXT("%s::%s"),
			*GetCurrentRule()->LocalizationDomain.ToString(), *TextId.ToString());
		FPlatformApplicationMisc::ClipboardCopy(*Reference);
		SetStatus(FString::Printf(TEXT("Copied localization reference %s and opened NKM Localization."), *Reference));
	}
	FGlobalTabmanager::Get()->TryInvokeTab(FName(TEXT("NKMLocalizationDashboard")));
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleRefreshClicked()
{
	RefreshSources(true);
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleNewClicked()
{
	if (!ConfirmSaveOrDiscard(LOCTEXT("CreateDialogueSourceAction", "creating a new Dialogue source")))
	{
		return FReply::Handled();
	}
	if (RuleSet.Rules.IsEmpty())
	{
		SetStatus(TEXT("The Dialogue RuleSet has no source rules."), true);
		return FReply::Handled();
	}

	IDesktopPlatform* DesktopPlatform = FDesktopPlatformModule::Get();
	if (!DesktopPlatform)
	{
		SetStatus(TEXT("The platform file dialog is unavailable."), true);
		return FReply::Handled();
	}

	const FString DefaultDirectory = ResolveProjectPath(RuleSet.Rules[0].SourceRoot);
	TArray<FString> SelectedFiles;
	const void* ParentWindow = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr);
	if (!DesktopPlatform->SaveFileDialog(
			ParentWindow,
			TEXT("Create Dialogue JSON"),
			DefaultDirectory,
			TEXT("NewDialogue.dialogue.json"),
			TEXT("Dialogue JSON (*.dialogue.json)|*.dialogue.json"),
			EFileDialogFlags::None,
			SelectedFiles)
		|| SelectedFiles.IsEmpty())
	{
		return FReply::Handled();
	}

	FString SourcePath = FPaths::ConvertRelativePathToFull(SelectedFiles[0]);
	FPaths::NormalizeFilename(SourcePath);
	if (!SourcePath.EndsWith(TEXT(".dialogue.json"), ESearchCase::IgnoreCase))
	{
		SourcePath += TEXT(".dialogue.json");
	}
	if (IFileManager::Get().FileExists(*SourcePath))
	{
		SetStatus(FString::Printf(TEXT("A Dialogue source already exists at '%s'."), *SourcePath), true);
		return FReply::Handled();
	}

	int32 MatchingRuleIndex = INDEX_NONE;
	FString RelativeSourcePath;
	for (int32 RuleIndex = 0; RuleIndex < RuleSet.Rules.Num(); ++RuleIndex)
	{
		const FString SourceRoot = ResolveProjectPath(RuleSet.Rules[RuleIndex].SourceRoot);
		if (!FPaths::IsUnderDirectory(SourcePath, SourceRoot))
		{
			continue;
		}
		FString CandidateRelativePath = SourcePath;
		FPaths::MakePathRelativeTo(CandidateRelativePath, *(SourceRoot / TEXT("")));
		FPaths::NormalizeFilename(CandidateRelativePath);
		if (CandidateRelativePath.MatchesWildcard(
			RuleSet.Rules[RuleIndex].IncludePattern, ESearchCase::IgnoreCase))
		{
			MatchingRuleIndex = RuleIndex;
			RelativeSourcePath = MoveTemp(CandidateRelativePath);
			break;
		}
	}
	if (MatchingRuleIndex == INDEX_NONE)
	{
		SetStatus(TEXT("Choose a filename and folder covered by a registered Dialogue RuleSet source rule."), true);
		return FReply::Handled();
	}

	FString DialogueId = RelativeSourcePath.LeftChop(FCString::Strlen(TEXT(".dialogue.json")));
	DialogueId.ReplaceInline(TEXT("/"), TEXT("."));
	DialogueId.ReplaceInline(TEXT("\\"), TEXT("."));
	DialogueId.ReplaceInline(TEXT(" "), TEXT("_"));

	FString SourceText;
	FString Error;
	FNKMLocalizationTargetLock TargetLock;
	if (!TargetLock.Acquire(Error)) { SetStatus(Error, true); return FReply::Handled(); }
	if (!FTerDialogueCompiler::BuildStarterSource(DialogueId, SourceText, Error))
	{
		SetStatus(Error, true);
		return FReply::Handled();
	}

	TStrongObjectPtr<UTerDialogueScriptDataAsset> ValidationAsset(
		NewObject<UTerDialogueScriptDataAsset>(GetTransientPackage()));
	TArray<FName> SpeakerIds;
	TArray<FTerDialogueLocalizationSourceRecord> LocalizationRecords;
	if (!FTerDialogueCompiler::ParseSource(
			SourceText,
			RuleSet.Rules[MatchingRuleIndex],
			*ValidationAsset,
			SpeakerIds,
			LocalizationRecords,
			Error))
	{
		SetStatus(FString::Printf(TEXT("The starter Dialogue failed validation: %s"), *Error), true);
		return FReply::Handled();
	}

	const FString SourceDirectory = FPaths::GetPath(SourcePath);
	if (!IFileManager::Get().MakeDirectory(*SourceDirectory, true))
	{
		SetStatus(FString::Printf(TEXT("Failed to create Dialogue source folder '%s'."), *SourceDirectory), true);
		return FReply::Handled();
	}
	const FString TemporaryPath = SourcePath + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(
			SourceText, *TemporaryPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		|| !IFileManager::Get().Move(*SourcePath, *TemporaryPath, false, true))
	{
		IFileManager::Get().Delete(*TemporaryPath);
		SetStatus(FString::Printf(TEXT("Failed to create Dialogue source '%s'."), *SourcePath), true);
		return FReply::Handled();
	}

	RefreshSources(false);
	const TSharedPtr<FTerDialogueSourceItem>* CreatedItem = Sources.FindByPredicate(
		[&SourcePath](const TSharedPtr<FTerDialogueSourceItem>& Item)
		{
			return Item.IsValid() && FPaths::IsSamePath(Item->Path, SourcePath);
		});
	if (!CreatedItem)
	{
		SetStatus(FString::Printf(
			TEXT("Created '%s', but its RuleSet did not rediscover it. Check the rule include pattern."),
			*SourcePath), true);
		return FReply::Handled();
	}
	OpenSource(*CreatedItem, false);
	SetStatus(FString::Printf(TEXT("Created and opened %s"), *FPaths::GetCleanFilename(SourcePath)));
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleReloadClicked()
{
	if (CurrentSource.IsValid()
		&& ConfirmSaveOrDiscard(LOCTEXT("ReloadSourceAction", "reloading the Dialogue JSON")))
	{
		OpenSource(CurrentSource, false);
	}
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleSaveClicked()
{
	FString Error;
	if (SaveCurrentSource(Error))
	{
		SetStatus(TEXT("Dialogue JSON saved."));
		RefreshTranslationStatus();
	}
	else
	{
		SetStatus(Error, true);
		FocusNodeReferencedByError(Error);
	}
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleCompileClicked()
{
	FString Error;
	if (!SaveCurrentSource(Error) || !CompileDialogueSources(false, Error))
	{
		SetStatus(Error, true);
		FocusNodeReferencedByError(Error);
		return FReply::Handled();
	}
	RebuildLocalizationIndex();
	SetStatus(TEXT("Dialogue JSON saved; PDA and localization sources compiled."));
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleDeleteSourceClicked()
{
	if (!CurrentSource.IsValid() || !GetCurrentRule()
		|| !ConfirmSaveOrDiscard(LOCTEXT("DeleteJsonAction", "deleting this Dialogue JSON")))
	{
		return FReply::Handled();
	}
	const FString Path = ResolveProjectPath(CurrentSource->Path);
	const FString Root = ResolveProjectPath(GetCurrentRule()->SourceRoot);
	if (!FPaths::IsUnderDirectory(Path, Root) || !FPaths::IsUnderDirectory(Path, FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()))
		|| FPaths::GetExtension(Path) != TEXT("json"))
	{
		SetStatus(TEXT("Delete refused: source must be a JSON inside its registered project source root."), true);
		return FReply::Handled();
	}
	if (FMessageDialog::Open(EAppMsgType::YesNo, FText::FromString(FString::Printf(
		TEXT("Remove this source JSON?\n%s\n\nA recoverable copy will be kept in Saved/TerDialogue/Deleted. Generated assets and translations are retained; review references using Clean Stale Assets separately."), *Path))) != EAppReturnType::Yes)
	{
		return FReply::Handled();
	}
	FString Error;
	if (!PrepareFileForWrite(Path, Error)) { SetStatus(Error, true); return FReply::Handled(); }
	const FString Backup = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir())
		/ TEXT("TerDialogue/Deleted") / FGuid::NewGuid().ToString(EGuidFormats::Digits) / FPaths::GetCleanFilename(Path);
	if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Backup), true)
		|| IFileManager::Get().Copy(*Backup, *Path, false, false) != COPY_OK)
	{
		SetStatus(TEXT("Could not create deletion backup; original JSON was retained."), true);
		return FReply::Handled();
	}
	StopWatchingCurrentSource();
	FNKMLocalizationPublishTransaction Deletion;
	const FString RuleSetPath = GetDefault<UTerDialogueEditorSettings>()->RuleSetFile.FilePath;
	const FString InventoryPath = ResolveProjectPath(RuleSetPath) + TEXT(".inventory.json");
	if (!Deletion.CaptureFile(Path, Error, true) || !Deletion.CaptureFile(InventoryPath, Error, true) || !PrepareFileForWrite(InventoryPath, Error)
		|| !TerDialoguePathSettings::ForgetSource(*GetCurrentRule(), Path, RuleSetPath, Error))
	{
		StartWatchingCurrentSource();
		SetStatus(Error, true);
		return FReply::Handled();
	}
	// Inventory was already changed by ForgetSource. Record it before deletion,
	// so a failed delete restores our own inventory change rather than preserving
	// it as an external edit.
	if (!Deletion.RecordFileWrite(InventoryPath, Error))
	{ StartWatchingCurrentSource(); SetStatus(Error, true); return FReply::Handled(); }
	if (!IFileManager::Get().Delete(*Path, true, false))
	{
		StartWatchingCurrentSource();
		SetStatus(TEXT("Could not remove source JSON; recovery copy is available at: ") + Backup, true);
		return FReply::Handled();
	}
	if (!Deletion.RecordFileWrite(Path, Error) || !Deletion.RecordFileWrite(InventoryPath, Error) || !Deletion.Commit(&Error))
	{ StartWatchingCurrentSource(); SetStatus(Error, true); return FReply::Handled(); }
	DeletedSourcePath = Path;
	DeletedSourceBackupPath = Backup;
	if (Graph.IsValid()) { Graph->RemoveOnGraphChangedHandler(GraphChangedHandle); }
	GraphChangedHandle.Reset();
	GraphEditor.Reset();
	DetailsView->SetObject(nullptr);
	Graph.Reset();
	CurrentSource.Reset();
	GraphHost->SetContent(SNew(STextBlock).Text(LOCTEXT("DeletedGraph", "Source removed. Use Restore Deleted JSON to recover it.")));
	if (Palette.IsValid()) { Palette->SetGraph(nullptr); }
	bSemanticDirty = bLayoutDirty = bChoiceKeyMigrationPending = bExternalChangePending = false;
	RefreshSources(false);
	SetStatus(TEXT("JSON removed; recovery copy: ") + Backup);
	return FReply::Handled();
}

void STerDialogueGraphEditor::DeleteSourceFromMenu(TSharedPtr<FTerDialogueSourceItem> Item)
{
	if (CurrentSource != Item) { OpenSource(Item); }
	if (CurrentSource == Item) { HandleDeleteSourceClicked(); }
}

FReply STerDialogueGraphEditor::HandleRestoreDeletedSourceClicked()
{
	if (DeletedSourceBackupPath.IsEmpty()) { return FReply::Handled(); }
	if (IFileManager::Get().FileExists(*DeletedSourcePath))
	{
		SetStatus(TEXT("Restore refused: a JSON already exists at the original path."), true);
		return FReply::Handled();
	}
	if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(DeletedSourcePath), true)
		|| IFileManager::Get().Copy(*DeletedSourcePath, *DeletedSourceBackupPath, false, false) != COPY_OK)
	{
		SetStatus(TEXT("Restore failed; the recovery copy was retained."), true);
		return FReply::Handled();
	}
	const FString RestoredPath = DeletedSourcePath;
	DeletedSourcePath.Reset();
	DeletedSourceBackupPath.Reset();
	RefreshSources(false);
	for (const auto& Source : Sources)
	{
		if (FPaths::IsSamePath(Source->Path, RestoredPath)) { OpenSource(Source); break; }
	}
	SetStatus(TEXT("Restored JSON: ") + RestoredPath);
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleMigrateAllClicked()
{
	if (!ConfirmSaveOrDiscard(LOCTEXT("MigrateAllDialogueSourcesAction", "migrating all Dialogue sources")))
	{
		return FReply::Handled();
	}

	struct FMigrationFile
	{
		FString Path;
		FString MigratedJson;
		int32 MigratedKeyCount = 0;
	};
	TArray<FMigrationFile> FilesToMigrate;
	TArray<FNKMLocalizationFileChange> Changes;
	TArray<FNKMTextIdentityRedirect> Redirects;
	int32 TotalMigratedKeyCount = 0;
	for (const TSharedPtr<FTerDialogueSourceItem>& Source : Sources)
	{
		FString SourceJson;
		FString MigratedJson;
		FString Error;
		int32 MigratedKeyCount = 0;
		if (!Source.IsValid() || !FFileHelper::LoadFileToString(SourceJson, *Source->Path)
			|| !UTerDialogueEdGraphNode::MigrateLegacyChoiceTextIdsInJson(
				SourceJson, MigratedJson, MigratedKeyCount, Error))
		{
			SetStatus(Error.IsEmpty()
				? FString::Printf(TEXT("Failed to scan '%s'."), Source.IsValid() ? *Source->Path : TEXT("<invalid source>"))
				: Error,
				true);
			return FReply::Handled();
		}
		if (MigratedKeyCount > 0)
		{
			if (!RuleSet.Rules.IsValidIndex(Source->RuleIndex))
			{
				SetStatus(FString::Printf(TEXT("No migration rule is available for '%s'."), *Source->Path), true);
				return FReply::Handled();
			}
			TStrongObjectPtr<UTerDialogueScriptDataAsset> ValidationAsset(
				NewObject<UTerDialogueScriptDataAsset>(GetTransientPackage()));
			TArray<FName> SpeakerIds;
			TArray<FTerDialogueLocalizationSourceRecord> LocalizationRecords;
			if (!FTerDialogueCompiler::ParseSource(
				MigratedJson,
				RuleSet.Rules[Source->RuleIndex],
				*ValidationAsset,
				SpeakerIds,
				LocalizationRecords,
				Error))
			{
				SetStatus(FString::Printf(TEXT("Migrated '%s' did not validate: %s"), *Source->Path, *Error), true);
				return FReply::Handled();
			}
			FilesToMigrate.Add({Source->Path, MoveTemp(MigratedJson), MigratedKeyCount});
			const FString& UpdatedJson = FilesToMigrate.Last().MigratedJson;
			Changes.Add({Source->Path, SourceJson, UpdatedJson});
			TArray<FTerDialogueLocalizationSourceRecord> OriginalRecords;
			if (!FTerDialogueCompiler::ParseSource(SourceJson, RuleSet.Rules[Source->RuleIndex],
				*ValidationAsset, SpeakerIds, OriginalRecords, Error))
			{
				SetStatus(Error, true); return FReply::Handled();
			}
			for (int32 Index = 0; Index < OriginalRecords.Num(); ++Index)
			{
				if (LocalizationRecords.IsValidIndex(Index) && OriginalRecords[Index].TextId != LocalizationRecords[Index].TextId)
				{
					Redirects.Add({OriginalRecords[Index].Domain.ToString(), OriginalRecords[Index].TextId.ToString(),
						LocalizationRecords[Index].Domain.ToString(), LocalizationRecords[Index].TextId.ToString(), OriginalRecords[Index].Source});
				}
			}
			TotalMigratedKeyCount += MigratedKeyCount;
		}
	}

	if (FilesToMigrate.IsEmpty())
	{
		SetStatus(FString::Printf(TEXT("Migration scan complete: %d source(s), no legacy generated Line/Choice keys."), Sources.Num()));
		return FReply::Handled();
	}
	FString PlanError;
	if (!FNKMTextIdentityMigration::Plan(ResolveProjectPath(GetDefault<UNKMLocalizationSettings>()->GetNormalizedLocalizationTargetRoot()),
		Redirects, Changes, PlanError))
	{
		SetStatus(PlanError, true); return FReply::Handled();
	}
	// Rename the authoritative localization entries too; otherwise invalid old keys survive Sync.
	TSet<FString> LocalizationSources;
	for (const auto& Rule : RuleSet.Rules) { LocalizationSources.Add(ResolveProjectPath(Rule.LocalizationSourcePath)); }
	for (const FString& Path : LocalizationSources)
	{
		if (!IFileManager::Get().FileExists(*Path)) { continue; }
		FNKMLocalizationFileChange Change;
		Change.Path = Path;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Change.Original, *Path)
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Change.Original), Root) || !Root.IsValid())
		{ SetStatus(TEXT("Cannot read localization source: ") + Path, true); return FReply::Handled(); }
		const TArray<TSharedPtr<FJsonValue>>* Tables = nullptr;
		bool bChanged = false;
		if (Root->TryGetArrayField(TEXT("tables"), Tables))
		{
			for (const auto& TableValue : *Tables)
			{
				auto Table = TableValue->AsObject();
				const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
				FString Namespace;
				if (!Table.IsValid() || !Table->TryGetStringField(TEXT("id"), Namespace) || !Table->TryGetArrayField(TEXT("entries"), Entries)) { continue; }
				TSet<FString> Keys;
				for (const auto& EntryValue : *Entries)
				{
					auto Entry = EntryValue->AsObject();
					FString Key;
					if (!Entry.IsValid() || !Entry->TryGetStringField(TEXT("key"), Key)) { continue; }
					for (const auto& Redirect : Redirects)
					{
						if (Namespace == Redirect.FromNamespace && Key == Redirect.FromKey)
						{ Key = Redirect.ToKey; Entry->SetStringField(TEXT("key"), Key); bChanged = true; break; }
					}
					if (Keys.Contains(Key)) { SetStatus(TEXT("Key migration collision: ") + Key, true); return FReply::Handled(); }
					Keys.Add(Key);
				}
			}
		}
		if (bChanged)
		{
			FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Change.Updated));
			Changes.Add(MoveTemp(Change));
		}
	}
	if (FMessageDialog::Open(
		EAppMsgType::YesNo,
		FText::Format(
			LOCTEXT(
				"ConfirmMigrateAllDialogueSources",
				"Migrate {0} generated localization key(s) in {1} Dialogue source file(s)? PO/archive translations will be copied to the new identities. All changed files are backed up in Saved/NKMLocalization/Migrations."),
			FText::AsNumber(TotalMigratedKeyCount),
			FText::AsNumber(FilesToMigrate.Num()))) != EAppReturnType::Yes)
	{
		SetStatus(TEXT("Dialogue migration cancelled."));
		return FReply::Handled();
	}

	FString Error;
	for (const auto& File : Changes)
	{
		if (!PrepareFileForWrite(File.Path, Error))
		{
			SetStatus(Error, true);
			return FReply::Handled();
		}
	}
	FString BackupRoot;
	if (!FNKMTextIdentityMigration::Apply(Changes, BackupRoot, Error))
	{ SetStatus(Error, true); return FReply::Handled(); }

	if (!CompileDialogueSources(true, Error))
	{
		SetStatus(FString::Printf(
			TEXT("Migrated source keys, but compile/sync failed: %s. Backups: %s"),
			*Error, *BackupRoot), true);
		return FReply::Handled();
	}
	RefreshSources(false);
	SetStatus(FString::Printf(
		TEXT("Migrated %d generated key(s) in %d file(s); Dialogue assets and localization were rebuilt. Run Build All to rebuild LocRes."),
		TotalMigratedKeyCount,
		FilesToMigrate.Num()));
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleCleanStaleAssetsClicked()
{
	TArray<FString> StaleObjectPaths;
	FString Error;
	if (!FTerDialogueCompiler::FindStaleGeneratedAssets(RuleSet, StaleObjectPaths, Error))
	{
		SetStatus(Error, true);
		return FReply::Handled();
	}
	if (StaleObjectPaths.IsEmpty())
	{
		SetStatus(TEXT("No stale generated Dialogue assets were found."));
		return FReply::Handled();
	}
	const FString Preview = FString::Join(StaleObjectPaths, LINE_TERMINATOR);
	if (FMessageDialog::Open(
		EAppMsgType::YesNo,
		FText::FromString(FString::Printf(
			TEXT("Delete %d stale generated Dialogue asset(s)?\n\n%s"),
			StaleObjectPaths.Num(), *Preview))) != EAppReturnType::Yes)
	{
		SetStatus(TEXT("Stale Dialogue asset cleanup cancelled."));
		return FReply::Handled();
	}
	TArray<UObject*> AssetsToDelete;
	for (const FString& ObjectPath : StaleObjectPaths)
	{
		if (UObject* Asset = LoadObject<UObject>(nullptr, *ObjectPath))
		{
			AssetsToDelete.Add(Asset);
		}
	}
	const int32 DeletedCount = ObjectTools::DeleteObjects(AssetsToDelete, false);
	SetStatus(FString::Printf(TEXT("Deleted %d of %d stale generated Dialogue asset(s)."),
		DeletedCount, StaleObjectPaths.Num()), DeletedCount != StaleObjectPaths.Num());
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleRestoreBackupClicked()
{
	if (FMessageDialog::Open(EAppMsgType::YesNo,
		LOCTEXT("ConfirmRestoreBackup", "Restore the previous saved JSON and discard current unsaved edits?"))
		!= EAppReturnType::Yes)
	{
		return FReply::Handled();
	}
	FString Error;
	if (RestoreBackup(Error))
	{
		SetStatus(TEXT("Previous Dialogue JSON restored from backup."));
	}
	else
	{
		SetStatus(Error, true);
	}
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleUndoClicked()
{
	if (GEditor)
	{
		GEditor->UndoTransaction();
	}
	return FReply::Handled();
}

FReply STerDialogueGraphEditor::HandleRedoClicked()
{
	if (GEditor)
	{
		GEditor->RedoTransaction();
	}
	return FReply::Handled();
}

TSharedRef<ITableRow> STerDialogueGraphEditor::GenerateSourceRow(
	TSharedPtr<FTerDialogueSourceItem> Item,
	const TSharedRef<STableViewBase>& OwnerTable) const
{
	return SNew(STableRow<TSharedPtr<FTerDialogueSourceItem>>, OwnerTable)
	[
		SNew(STextBlock)
		.Text(FText::FromString(Item ? Item->Label : FString()))
		.Font(Item && Item->bFolder ? FAppStyle::GetFontStyle(TEXT("BoldFont")) : FAppStyle::GetFontStyle(TEXT("NormalFont")))
		.ToolTipText(FText::FromString(Item.IsValid() ? Item->Path : FString()))
	];
}

void STerDialogueGraphEditor::HandleSourceDoubleClicked(TSharedPtr<FTerDialogueSourceItem> Item)
{
	if (Item && Item->bFolder) { SourceList->SetItemExpansion(Item, !SourceList->IsItemExpanded(Item)); }
	else { OpenSource(Item); SyncSourceSelection(); }
}

void STerDialogueGraphEditor::RebuildSourceTree()
{
	TerDialogueSourceBrowser::BuildTree(Sources, RuleSet, SourceQuery, SourceRoots);
	if (!SourceList) { return; }
	TGuardValue<bool> RestoreGuard(bRestoringSourceTree, true);
	SourceList->RequestTreeRefresh();
	TFunction<void(const TArray<TSharedPtr<FTerDialogueSourceItem>>&)> Expand = [&](const auto& Items)
	{
		for (const auto& Item : Items)
		{
			if (!Item->bFolder) { continue; }
			SourceList->SetItemExpansion(Item, !SourceQuery.IsEmpty() || ExpandedSourceFolders.Contains(Item->Key));
			Expand(Item->Children);
		}
	};
	Expand(SourceRoots);
	SyncSourceSelection();
}

void STerDialogueGraphEditor::SyncSourceSelection(bool bReveal)
{
	if (!SourceList || !CurrentSource) { return; }
	TFunction<bool(const TArray<TSharedPtr<FTerDialogueSourceItem>>&)> Find = [&](const auto& Items)
	{
		for (const auto& Item : Items)
		{
			if (Item == CurrentSource) { return true; }
			if (Item->bFolder && Find(Item->Children))
			{ if (bReveal) { SourceList->SetItemExpansion(Item, true); } return true; }
		}
		return false;
	};
	if (Find(SourceRoots))
	{ SourceList->SetSelection(CurrentSource, ESelectInfo::Direct); if (bReveal) { SourceList->RequestScrollIntoView(CurrentSource); } }
	else { SourceList->ClearSelection(); }
}

UTerDialogueEdGraphNode* STerDialogueGraphEditor::GetSelectedDialogueNode() const
{
	if (!GraphEditor) { return nullptr; }
	const auto Selection = GraphEditor->GetSelectedNodes();
	return Selection.Num() == 1 ? Cast<UTerDialogueEdGraphNode>(*Selection.CreateConstIterator()) : nullptr;
}

void STerDialogueGraphEditor::RefreshJumpTargets()
{
	TerDialogueSourceBrowser::GetJumpTargets(GetSelectedDialogueNode(), JumpTargetOptions);
	if (JumpTargetCombo) { JumpTargetCombo->RefreshOptions(); }
}

FText STerDialogueGraphEditor::GetJumpTargetText() const
{
	const auto* Node = GetSelectedDialogueNode();
	const auto* Output = Node ? Node->GetOutputPin(UTerDialogueEdGraphNode::TargetPinName) : nullptr;
	const auto* Target = Output && Output->LinkedTo.Num() == 1 ? Cast<UTerDialogueEdGraphNode>(Output->LinkedTo[0]->GetOwningNode()) : nullptr;
	return Target ? FText::FromString(TEXT("Jump: ") + Target->NodeId.ToString()) : LOCTEXT("ChooseJumpTarget", "Choose Jump target...");
}

void STerDialogueGraphEditor::HandleJumpTargetChanged(TSharedPtr<FString> Id, ESelectInfo::Type SelectInfo)
{
	if (!Id || SelectInfo == ESelectInfo::Direct || SelectInfo == ESelectInfo::OnNavigation) { return; }
	const FScopedTransaction Transaction(LOCTEXT("SelectJumpTarget", "Select Dialogue Jump Target"));
	if (!TerDialogueSourceBrowser::ConnectJump(GetSelectedDialogueNode(), FName(**Id)))
	{ SetStatus(TEXT("Jump target is missing, ambiguous or cannot accept a flow connection."), true); }
}

void STerDialogueGraphEditor::HandleNodeDoubleClicked(UEdGraphNode* Object)
{
	auto* Node = Cast<UTerDialogueEdGraphNode>(Object);
	if (Node && Node->NodeType == ETerDialogueNodeType::SubDialogue)
	{ GraphEditor->ClearSelectionSet(); GraphEditor->SetNodeSelection(Node, true); HandleOpenSubDialogue(); }
}

FReply STerDialogueGraphEditor::HandleOpenSubDialogue()
{
	const auto* Node = GetSelectedDialogueNode();
	if (!Node || Node->NodeType != ETerDialogueNodeType::SubDialogue) { return FReply::Handled(); }
	const auto* Script = Cast<UTerDialogueScriptDataAsset>(Node->SubDialogueAsset.TryLoad());
	if (!Script) { SetStatus(TEXT("Could not load the selected Sub-Dialogue script asset."), true); return FReply::Handled(); }
	const auto Source = TerDialogueSourceBrowser::FindGeneratedSource(Sources, RuleSet, Script->GeneratedSourcePath, Script->GeneratedRuleId);
	if (!Source) { SetStatus(TEXT("Sub-Dialogue source is missing, ambiguous or not registered. Refresh Sources / check path rules and recompile its JSON. Generated assets cannot reconstruct missing source."), true); return FReply::Handled(); }
	OpenSource(Source); // Existing Save / Discard / Cancel confirmation remains authoritative.
	if (CurrentSource == Source)
	{ if (SourceSearchBox) { SourceSearchBox->SetText(FText()); } SyncSourceSelection(true); }
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
