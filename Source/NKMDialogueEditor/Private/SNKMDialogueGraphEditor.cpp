#include "SNKMDialogueGraphEditor.h"

#include "Dialogue/NKMDialogueGameplayTags.h"
#include "Dialogue/NKMDialogueScriptDataAsset.h"
#include "DesktopPlatformModule.h"
#include "DirectoryWatcherModule.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraph/EdGraphSchema.h"
#include "EdGraphUtilities.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/GenericCommands.h"
#include "Framework/Docking/TabManager.h"
#include "GraphEditor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "IDesktopPlatform.h"
#include "IDirectoryWatcher.h"
#include "IDetailsView.h"
#include "Misc/FileHelper.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "NKMDialogueEditorSettings.h"
#include "NKMDialogueGraphEditorTypes.h"
#include "NKMDialogueLocalizationAdapter.h"
#include "NKMDialogueTranslationStatus.h"
#include "NKMLocalizationSettings.h"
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
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"

#define LOCTEXT_NAMESPACE "SNKMDialogueGraphEditor"

class SNKMDialogueGraphPalette final : public SGraphPalette
{
public:
	SLATE_BEGIN_ARGS(SNKMDialogueGraphPalette) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		SGraphPalette::Construct(SGraphPalette::FArguments().AutoExpandActionMenu(true));
	}

	void SetGraph(UNKMDialogueEdGraph* InGraph)
	{
		Graph = InGraph;
		RefreshActionsList(false);
	}

protected:
	virtual void CollectAllActions(FGraphActionListBuilderBase& OutAllActions) override
	{
		UNKMDialogueEdGraph* DialogueGraph = Graph.Get();
		if (!DialogueGraph || !DialogueGraph->GetSchema())
		{
			return;
		}

		FGraphContextMenuBuilder ContextBuilder(DialogueGraph);
		DialogueGraph->GetSchema()->GetGraphContextActions(ContextBuilder);
		OutAllActions.Append(ContextBuilder);
	}

private:
	TWeakObjectPtr<UNKMDialogueEdGraph> Graph;
};

namespace
{
	FString ResolveProjectPath(const FString& Path)
	{
		FString Resolved = FPaths::IsRelative(Path)
			? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Path)
			: FPaths::ConvertRelativePathToFull(Path);
		FPaths::NormalizeFilename(Resolved);
		return Resolved;
	}

	FString NodeTypeToString(const ENKMDialogueNodeType NodeType)
	{
		if (const UEnum* Enum = StaticEnum<ENKMDialogueNodeType>())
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
		const TArray<FNKMDialogueFormatBinding>& Bindings,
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
		TSet<FName> RequiredNames;
		for (const FString& ArgumentName : ArgumentNames)
		{
			RequiredNames.Add(FName(*ArgumentName));
		}

		TSet<FName> Names;
		TArray<TSharedPtr<FJsonValue>> Values;
		for (const FNKMDialogueFormatBinding& Binding : Bindings)
		{
			if (Binding.ArgumentName.IsNone() || Binding.ProviderId.IsNone() || Binding.ValueKey.IsNone()
				|| Names.Contains(Binding.ArgumentName))
			{
				OutError = TEXT("Format arguments require unique names, providers, and value keys.");
				return false;
			}
			Names.Add(Binding.ArgumentName);
			const TSharedRef<FJsonObject> Value = MakeShared<FJsonObject>();
			Value->SetStringField(TEXT("name"), Binding.ArgumentName.ToString());
			Value->SetStringField(TEXT("type"), FormatArgumentTypeToString(Binding.ArgumentType));
			Value->SetStringField(TEXT("provider"), Binding.ProviderId.ToString());
			Value->SetStringField(TEXT("key"), Binding.ValueKey.ToString());
			Values.Add(MakeShared<FJsonValueObject>(Value));
		}
		bool bArgumentsMatch = Names.Num() == RequiredNames.Num();
		for (const FName RequiredName : RequiredNames)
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

	UNKMDialogueEdGraphNode* GetLinkedTarget(const UNKMDialogueEdGraphNode& Node, const FName PinName)
	{
		const UEdGraphPin* OutputPin = Node.GetOutputPin(PinName);
		return OutputPin && OutputPin->LinkedTo.Num() == 1
			? Cast<UNKMDialogueEdGraphNode>(OutputPin->LinkedTo[0]->GetOwningNode())
			: nullptr;
	}

	bool AddTargetField(
		const UNKMDialogueEdGraphNode& Node,
		const FName PinName,
		const TCHAR* FieldName,
		const TSharedRef<FJsonObject>& JsonNode,
		FString& OutError)
	{
		const UNKMDialogueEdGraphNode* Target = GetLinkedTarget(Node, PinName);
		if (!Target || Target->NodeId.IsNone())
		{
			OutError = FString::Printf(TEXT("Node '%s' requires a connected %s target."),
				*Node.NodeId.ToString(), FieldName);
			return false;
		}
		JsonNode->SetStringField(FieldName, Target->NodeId.ToString());
		return true;
	}

	FLinearColor TranslationStatusColor(const ENKMDialogueTranslationStatus State)
	{
		switch (State)
		{
		case ENKMDialogueTranslationStatus::Native: return FLinearColor(0.10f, 0.32f, 0.72f);
		case ENKMDialogueTranslationStatus::Translated: return FLinearColor(0.12f, 0.55f, 0.20f);
		case ENKMDialogueTranslationStatus::NotGenerated: return FLinearColor(0.72f, 0.55f, 0.08f);
		case ENKMDialogueTranslationStatus::Stale: return FLinearColor(0.85f, 0.38f, 0.05f);
		case ENKMDialogueTranslationStatus::Invalid: return FLinearColor(0.70f, 0.08f, 0.48f);
		default: return FLinearColor(0.72f, 0.08f, 0.10f);
		}
	}
}

void SNKMDialogueGraphEditor::Construct(const FArguments& InArgs)
{
	CommandList = MakeShared<FUICommandList>();
	CommandList->MapAction(
		FGenericCommands::Get().Delete,
		FExecuteAction::CreateSP(this, &SNKMDialogueGraphEditor::DeleteSelectedNodes),
		FCanExecuteAction::CreateSP(this, &SNKMDialogueGraphEditor::CanDeleteSelectedNodes));
	CommandList->MapAction(
		FGenericCommands::Get().Undo,
		FExecuteAction::CreateLambda([]() { if (GEditor) { GEditor->UndoTransaction(); } }));
	CommandList->MapAction(
		FGenericCommands::Get().Redo,
		FExecuteAction::CreateLambda([]() { if (GEditor) { GEditor->RedoTransaction(); } }));
	CommandList->MapAction(
		FGenericCommands::Get().Copy,
		FExecuteAction::CreateSP(this, &SNKMDialogueGraphEditor::CopySelectedNodes),
		FCanExecuteAction::CreateSP(this, &SNKMDialogueGraphEditor::CanCopySelectedNodes));
	CommandList->MapAction(
		FGenericCommands::Get().Cut,
		FExecuteAction::CreateSP(this, &SNKMDialogueGraphEditor::CutSelectedNodes),
		FCanExecuteAction::CreateSP(this, &SNKMDialogueGraphEditor::CanCopySelectedNodes));
	CommandList->MapAction(
		FGenericCommands::Get().Paste,
		FExecuteAction::CreateSP(this, &SNKMDialogueGraphEditor::PasteNodes),
		FCanExecuteAction::CreateSP(this, &SNKMDialogueGraphEditor::CanPasteNodes));
	CommandList->MapAction(
		FGenericCommands::Get().Duplicate,
		FExecuteAction::CreateSP(this, &SNKMDialogueGraphEditor::DuplicateSelectedNodes),
		FCanExecuteAction::CreateSP(this, &SNKMDialogueGraphEditor::CanCopySelectedNodes));

	FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
	FDetailsViewArgs DetailsArgs;
	DetailsArgs.bAllowSearch = true;
	DetailsArgs.bHideSelectionTip = true;
	DetailsArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	DetailsView = PropertyEditor.CreateDetailView(DetailsArgs);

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
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleRefreshClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("NewDialogueJson", "New JSON"))
				.ToolTipText(LOCTEXT(
					"NewDialogueJsonTooltip",
					"Create a new Dialogue JSON inside a registered RuleSet source folder."))
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleNewClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Reload", "Reload JSON"))
				.IsEnabled_Lambda([this]() { return CurrentSource.IsValid(); })
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleReloadClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Save", "Save JSON"))
				.IsEnabled_Lambda([this]() { return Graph.IsValid(); })
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleSaveClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Compile", "Save + Compile"))
				.IsEnabled_Lambda([this]() { return Graph.IsValid(); })
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleCompileClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("MigrateAllLegacyChoiceKeys", "Migrate Legacy Keys"))
				.ToolTipText(LOCTEXT(
					"MigrateAllLegacyChoiceKeysTooltip",
					"Scan every registered Dialogue JSON and migrate legacy generated Choice localization keys. Creates .bak files, then recompiles Dialogue and localization data."))
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleMigrateAllClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("CleanStaleDialogueAssets", "Clean Stale Assets"))
				.ToolTipText(LOCTEXT("CleanStaleDialogueAssetsTooltip", "Preview and remove generated Dialogue assets whose registered JSON source no longer exists."))
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleCleanStaleAssetsClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Undo", "Undo"))
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleUndoClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("Redo", "Redo"))
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleRedoClicked)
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
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleRestoreBackupClicked)
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8.0f, 2.0f)
			[
				SNew(STextBlock)
				.Text(this, &SNKMDialogueGraphEditor::GetStatusText)
				.ColorAndOpacity(this, &SNKMDialogueGraphEditor::GetStatusColor)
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
				.OnGenerateWidget(this, &SNKMDialogueGraphEditor::GenerateCultureOption)
				.OnSelectionChanged(this, &SNKMDialogueGraphEditor::HandleCultureChanged)
				[
					SNew(STextBlock).Text(this, &SNKMDialogueGraphEditor::GetSelectedCultureText)
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("RefreshTranslationStatus", "Refresh Status"))
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleRefreshTranslationsClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton)
				.Text(LOCTEXT("NextTranslationIssue", "Next Issue"))
				.IsEnabled_Lambda([this]() { return !TranslationIssueNodes.IsEmpty(); })
				.OnClicked(this, &SNKMDialogueGraphEditor::HandleNextTranslationIssueClicked)
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(8.0f, 2.0f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(this, &SNKMDialogueGraphEditor::GetTranslationSummaryText)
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
				SNew(SButton).Text(LOCTEXT("FindNextNode", "Find Next")).OnClicked(this, &SNKMDialogueGraphEditor::HandleFindNodeClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton).Text(LOCTEXT("PreviewDefaultPath", "Preview Path")).OnClicked(this, &SNKMDialogueGraphEditor::HandlePreviewPathClicked)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.0f)
			[
				SNew(SButton).Text(LOCTEXT("OpenLocalizationForNode", "Localization / Copy Key")).OnClicked(this, &SNKMDialogueGraphEditor::HandleOpenLocalizationClicked)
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
					+ SVerticalBox::Slot().FillHeight(0.58f).Padding(2.0f)
					[
						SAssignNew(SourceList, SListView<TSharedPtr<FNKMDialogueSourceItem>>)
						.ListItemsSource(&Sources)
						.OnGenerateRow(this, &SNKMDialogueGraphEditor::GenerateSourceRow)
						.OnMouseButtonDoubleClick(this, &SNKMDialogueGraphEditor::HandleSourceDoubleClicked)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(2.0f, 8.0f, 2.0f, 2.0f)
					[
						SNew(STextBlock).Text(LOCTEXT("PaletteHeading", "Node Palette (drag onto graph)"))
					]
					+ SVerticalBox::Slot().FillHeight(0.42f).Padding(2.0f)
					[
						SAssignNew(Palette, SNKMDialogueGraphPalette)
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

SNKMDialogueGraphEditor::~SNKMDialogueGraphEditor()
{
	StopWatchingCurrentSource();
	if (Graph.IsValid() && GraphChangedHandle.IsValid())
	{
		Graph->RemoveOnGraphChangedHandler(GraphChangedHandle);
	}
	UNKMDialogueEdGraphNode::ClearLocalizationStatus();
}

void SNKMDialogueGraphEditor::Tick(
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

bool SNKMDialogueGraphEditor::CanCloseEditor()
{
	return ConfirmSaveOrDiscard(LOCTEXT("CloseEditorAction", "closing the Dialogue Editor"));
}

void SNKMDialogueGraphEditor::RefreshSources(const bool bCheckUnsavedChanges)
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
	UNKMDialogueEdGraphNode::ClearLocalizationStatus();
	Sources.Reset();
	CurrentSource.Reset();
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
	const FString RuleSetPath = GetDefault<UNKMDialogueEditorSettings>()->RuleSetFile.FilePath;
	if (!FNKMDialogueCompiler::LoadRuleSet(RuleSetPath, RuleSet, Error))
	{
		SetStatus(Error, true);
		return;
	}

	for (int32 RuleIndex = 0; RuleIndex < RuleSet.Rules.Num(); ++RuleIndex)
	{
		TArray<FString> RuleSources;
		if (!FNKMDialogueCompiler::DiscoverSources(RuleSet.Rules[RuleIndex], RuleSources, Error))
		{
			SetStatus(Error, true);
			return;
		}
		for (const FString& SourcePath : RuleSources)
		{
			TSharedPtr<FNKMDialogueSourceItem>& Item = Sources.Add_GetRef(MakeShared<FNKMDialogueSourceItem>());
			Item->Path = ResolveProjectPath(SourcePath);
			Item->RuleIndex = RuleIndex;
		}
	}
	Sources.Sort([](const TSharedPtr<FNKMDialogueSourceItem>& A, const TSharedPtr<FNKMDialogueSourceItem>& B)
	{
		return A->Path < B->Path;
	});
	if (SourceList.IsValid())
	{
		SourceList->RequestListRefresh();
	}
	RebuildLocalizationIndex();
	SetStatus(FString::Printf(TEXT("Found %d Dialogue sources."), Sources.Num()));
}

void SNKMDialogueGraphEditor::OpenSource(
	const TSharedPtr<FNKMDialogueSourceItem>& Item,
	const bool bCheckUnsavedChanges)
{
	if (!Item.IsValid())
	{
		return;
	}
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

bool SNKMDialogueGraphEditor::LoadGraphFromSource(const FNKMDialogueSourceItem& Item, FString& OutError)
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

	TStrongObjectPtr<UNKMDialogueScriptDataAsset> ParsedAsset(
		NewObject<UNKMDialogueScriptDataAsset>(GetTransientPackage()));
	TArray<FName> SpeakerIds;
	TArray<FNKMDialogueLocalizationSourceRecord> LocalizationRecords;
	if (!FNKMDialogueCompiler::ParseSource(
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
	for (const FNKMDialogueLocalizationSourceRecord& Record : LocalizationRecords)
	{
		SourceByTextId.Add(Record.TextId, Record.Source);
	}

	if (Graph.IsValid() && GraphChangedHandle.IsValid())
	{
		Graph->RemoveOnGraphChangedHandler(GraphChangedHandle);
	}
	GraphChangedHandle.Reset();
	UNKMDialogueEdGraphNode::ClearLocalizationStatus();
	Graph.Reset(NewObject<UNKMDialogueEdGraph>(GetTransientPackage(), NAME_None, RF_Transactional));
	Graph->Schema = UNKMDialogueEdGraphSchema::StaticClass();
	Graph->DialogueId = ParsedAsset->DialogueId;
	Graph->StyleTag = ParsedAsset->Presentation.StyleTag;
	Graph->EnterCueTag = ParsedAsset->Presentation.EnterCueTag;
	Graph->ExitCueTag = ParsedAsset->Presentation.ExitCueTag;
	Graph->SourcePath = Item.Path;
	Graph->RuleId = RuleSet.Rules[Item.RuleIndex].Id;
	Graph->SetNextSourceOrder(ParsedAsset->Nodes.Num());

	TMap<FName, UNKMDialogueEdGraphNode*> NodesById;
	for (int32 Index = 0; Index < ParsedAsset->Nodes.Num(); ++Index)
	{
		const FNKMDialogueNodeData& Data = ParsedAsset->Nodes[Index];
		UNKMDialogueEdGraphNode* Node = NewObject<UNKMDialogueEdGraphNode>(Graph.Get(), NAME_None, RF_Transactional);
		Node->NodeType = Data.Type;
		Node->NodeId = Data.NodeId;
		Node->SpeakerId = Data.SpeakerId;
		Node->TextId = Data.TextId;
		Node->SourceText = SourceByTextId.FindRef(Data.TextId);
		Node->FormatBindings = Data.FormatBindings;
		Node->EmotionTag = Data.EmotionTag;
		Node->PresentationCueTag = Data.PresentationCueTag;
		Node->VoiceAsset = Data.VoiceAsset;
		Node->MinimumDisplaySeconds = Data.MinimumDisplaySeconds;
		Node->ActionId = Data.ActionId;
		Node->SubDialogueAsset = Data.SubDialogueAsset;
		for (const FNKMDialogueMetadataValue& Parameter : Data.ActionData)
		{
			if (!Parameter.FieldId.IsNone())
			{
				Node->ActionParameters.Add(Parameter.FieldId, Parameter.NameValue);
			}
		}
		for (const FNKMDialogueMetadataValue& Metadata : Data.PresentationData)
		{
			if (Metadata.FieldId == TEXT("EnterMotion"))
			{
				Node->EnterMotionTag = Metadata.GameplayTagValue;
			}
			else if (Metadata.FieldId == TEXT("TextFormat") && Metadata.NameValue == TEXT("RichText"))
			{
				Node->TextFormat = ENKMDialogueEditorTextFormat::RichText;
			}
		}
		for (const FNKMDialogueBranchCase& RuntimeCase : Data.BranchCases)
		{
			FNKMDialogueEditorBranchCase& EditorCase = Node->BranchCases.AddDefaulted_GetRef();
			EditorCase.CaseId = RuntimeCase.CaseId;
			EditorCase.ConditionType = RuntimeCase.Condition.TypeTag == NKMDialogueTags::Condition_GameplayTagQuery
				? ENKMDialogueEditorConditionType::GameplayTagQuery
				: ENKMDialogueEditorConditionType::GameplayTag;
			EditorCase.ConditionTag = RuntimeCase.Condition.ValueTag;
			EditorCase.AllTags = RuntimeCase.Condition.AllTags;
			EditorCase.AnyTags = RuntimeCase.Condition.AnyTags;
			EditorCase.NoneTags = RuntimeCase.Condition.NoneTags;
			EditorCase.bNegate = RuntimeCase.Condition.bNegate;
		}
		for (const FNKMDialogueChoice& RuntimeChoice : Data.Choices)
		{
			FNKMDialogueEditorChoice& EditorChoice = Node->Choices.AddDefaulted_GetRef();
			EditorChoice.ChoiceId = RuntimeChoice.ChoiceId;
			EditorChoice.TextId = RuntimeChoice.TextId;
			EditorChoice.SourceText = SourceByTextId.FindRef(RuntimeChoice.TextId);
			EditorChoice.FormatBindings = RuntimeChoice.FormatBindings;
		}
		Node->SourceOrder = Index;
		Node->NodePosX = Index * 300;
		Node->NodePosY = Data.Type == ENKMDialogueNodeType::Branch ? -120 : 0;
		Graph->AddNode(Node, false, false);
		Node->CreateNewGuid();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		PendingLegacyChoiceKeyMigrationCount += Node->GetLegacyChoiceTextIdMigrationCount();
		NodesById.Add(Node->NodeId, Node);
	}
	bChoiceKeyMigrationPending = PendingLegacyChoiceKeyMigrationCount > 0;

	for (const FNKMDialogueNodeData& Data : ParsedAsset->Nodes)
	{
		UNKMDialogueEdGraphNode* const* SourceNode = NodesById.Find(Data.NodeId);
		if (!SourceNode)
		{
			continue;
		}
		auto Link = [&](const FName OutputPinName, const FName TargetId)
		{
			UNKMDialogueEdGraphNode* const* TargetNode = NodesById.Find(TargetId);
			if (TargetNode && (*SourceNode)->GetOutputPin(OutputPinName) && (*TargetNode)->GetInputPin())
			{
				(*SourceNode)->GetOutputPin(OutputPinName)->MakeLinkTo((*TargetNode)->GetInputPin());
			}
		};
		switch (Data.Type)
		{
		case ENKMDialogueNodeType::Entry:
		case ENKMDialogueNodeType::Line:
		case ENKMDialogueNodeType::Action:
		case ENKMDialogueNodeType::SubDialogue:
			Link(UNKMDialogueEdGraphNode::NextPinName, Data.NextNodeId);
			break;
		case ENKMDialogueNodeType::Branch:
			for (const FNKMDialogueBranchCase& BranchCase : Data.BranchCases)
			{
				Link(UNKMDialogueEdGraphNode::MakeCasePinName(BranchCase.CaseId), BranchCase.TargetNodeId);
			}
			Link(UNKMDialogueEdGraphNode::DefaultPinName, Data.DefaultNodeId);
			break;
		case ENKMDialogueNodeType::Choice:
			for (const FNKMDialogueChoice& Choice : Data.Choices)
			{
				Link(UNKMDialogueEdGraphNode::MakeChoicePinName(Choice.ChoiceId), Choice.TargetNodeId);
			}
			break;
		case ENKMDialogueNodeType::Jump: Link(UNKMDialogueEdGraphNode::TargetPinName, Data.JumpTargetNodeId); break;
		case ENKMDialogueNodeType::Return:
		case ENKMDialogueNodeType::End: break;
		}
	}
	LoadLayout(Item.Path, LastLayoutWarning);
	LastObservedSourceText = SourceText;
	return true;
}

void SNKMDialogueGraphEditor::RebuildGraphWidget()
{
	if (!Graph.IsValid() || !GraphHost.IsValid())
	{
		return;
	}
	SGraphEditor::FGraphEditorEvents Events;
	Events.OnSelectionChanged = SGraphEditor::FOnSelectionChanged::CreateSP(
		this, &SNKMDialogueGraphEditor::HandleGraphSelectionChanged);
	GraphEditor = SNew(SGraphEditor)
		.AdditionalCommands(CommandList)
		.GraphToEdit(Graph.Get())
		.GraphEvents(Events)
		.IsEditable(true)
		.ShowGraphStateOverlay(false);
	GraphChangedHandle = Graph->AddOnGraphChangedHandler(
		FOnGraphChanged::FDelegate::CreateSP(this, &SNKMDialogueGraphEditor::HandleGraphChanged));
	GraphHost->SetContent(GraphEditor.ToSharedRef());
	DetailsView->SetObject(Graph.Get());
	if (Palette.IsValid())
	{
		Palette->SetGraph(Graph.Get());
	}
	RefreshTranslationStatus();
}

void SNKMDialogueGraphEditor::HandleGraphChanged(const FEdGraphEditAction& Action)
{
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

void SNKMDialogueGraphEditor::HandleGraphSelectionChanged(const TSet<UObject*>& Selection)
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
}

void SNKMDialogueGraphEditor::DeleteSelectedNodes()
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
		if (UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(Selected))
		{
			Node->Modify();
			Node->DestroyNode();
		}
	}
}

bool SNKMDialogueGraphEditor::CanDeleteSelectedNodes() const
{
	return GraphEditor.IsValid() && GraphEditor->GetSelectedNodes().Num() > 0;
}

bool SNKMDialogueGraphEditor::CanCopySelectedNodes() const
{
	if (!GraphEditor.IsValid())
	{
		return false;
	}
	for (UObject* Object : GraphEditor->GetSelectedNodes())
	{
		const UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(Object);
		if (Node && Node->NodeType != ENKMDialogueNodeType::Entry && Node->CanDuplicateNode())
		{
			return true;
		}
	}
	return false;
}

void SNKMDialogueGraphEditor::CopySelectedNodes()
{
	if (!GraphEditor.IsValid())
	{
		return;
	}
	TSet<UObject*> NodesToCopy;
	for (UObject* Object : GraphEditor->GetSelectedNodes())
	{
		UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(Object);
		if (Node && Node->NodeType != ENKMDialogueNodeType::Entry && Node->CanDuplicateNode())
		{
			Node->PrepareForCopying();
			NodesToCopy.Add(Node);
		}
	}
	FString ExportedText;
	FEdGraphUtilities::ExportNodesToText(NodesToCopy, ExportedText);
	FPlatformApplicationMisc::ClipboardCopy(*ExportedText);
}

void SNKMDialogueGraphEditor::CutSelectedNodes()
{
	CopySelectedNodes();
	if (GraphEditor.IsValid())
	{
		for (UObject* Object : GraphEditor->GetSelectedNodes())
		{
			if (const UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(Object);
				Node && Node->NodeType == ENKMDialogueNodeType::Entry)
			{
				GraphEditor->SetNodeSelection(const_cast<UNKMDialogueEdGraphNode*>(Node), false);
			}
		}
	}
	DeleteSelectedNodes();
}

bool SNKMDialogueGraphEditor::CanPasteNodes() const
{
	FString ClipboardText;
	FPlatformApplicationMisc::ClipboardPaste(ClipboardText);
	return Graph.IsValid() && FEdGraphUtilities::CanImportNodesFromText(Graph.Get(), ClipboardText);
}

void SNKMDialogueGraphEditor::PasteNodes()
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
		UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(Imported);
		if (!Node || Node->NodeType == ENKMDialogueNodeType::Entry)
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

void SNKMDialogueGraphEditor::DuplicateSelectedNodes()
{
	CopySelectedNodes();
	PasteNodes();
}

bool SNKMDialogueGraphEditor::SaveCurrentSource(FString& OutError)
{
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

	TStrongObjectPtr<UNKMDialogueScriptDataAsset> ValidationAsset(
		NewObject<UNKMDialogueScriptDataAsset>(GetTransientPackage()));
	TArray<FName> SpeakerIds;
	TArray<FNKMDialogueLocalizationSourceRecord> LocalizationRecords;
	if (!FNKMDialogueCompiler::ParseSource(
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

bool SNKMDialogueGraphEditor::PrepareFileForWrite(const FString& Path, FString& OutError) const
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

bool SNKMDialogueGraphEditor::RestoreBackup(FString& OutError)
{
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

void SNKMDialogueGraphEditor::FocusNodeReferencedByError(const FString& Error)
{
	if (!Graph.IsValid() || !GraphEditor.IsValid())
	{
		return;
	}
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(RawNode);
			Node && ((!Node->NodeId.IsNone() && Error.Contains(Node->NodeId.ToString()))
				|| (!Node->TextId.IsNone() && Error.Contains(Node->TextId.ToString()))
				|| Node->Choices.ContainsByPredicate([&Error](const FNKMDialogueEditorChoice& Choice)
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

bool SNKMDialogueGraphEditor::BuildJson(FString& OutJson, FString& OutError) const
{
	if (!Graph.IsValid() || Graph->DialogueId.IsNone()
		|| !Graph->StyleTag.IsValid() || !Graph->EnterCueTag.IsValid() || !Graph->ExitCueTag.IsValid())
	{
		OutError = TEXT("Dialogue identity and root presentation tags are required.");
		return false;
	}

	TArray<UNKMDialogueEdGraphNode*> Nodes;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(RawNode))
		{
			Nodes.Add(Node);
		}
	}
	Nodes.Sort([](const UNKMDialogueEdGraphNode& A, const UNKMDialogueEdGraphNode& B)
	{
		return A.SourceOrder < B.SourceOrder;
	});

	UNKMDialogueEdGraphNode* EntryNode = nullptr;
	TSet<FName> NodeIds;
	for (UNKMDialogueEdGraphNode* Node : Nodes)
	{
		if (!Node || Node->NodeId.IsNone() || NodeIds.Contains(Node->NodeId))
		{
			OutError = Node
				? FString::Printf(TEXT("Node '%s' requires a unique, non-empty NodeId."), *Node->NodeId.ToString())
				: TEXT("Dialogue contains an invalid node.");
			return false;
		}
		NodeIds.Add(Node->NodeId);
		if (Node->NodeType == ENKMDialogueNodeType::Entry)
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
	Root->SetNumberField(TEXT("schemaVersion"), UNKMDialogueScriptDataAsset::SupportedSchemaVersion);
	Root->SetStringField(TEXT("dialogueId"), Graph->DialogueId.ToString());
	Root->SetStringField(TEXT("entryNodeId"), EntryNode->NodeId.ToString());
	const TSharedRef<FJsonObject> RootPresentation = MakeShared<FJsonObject>();
	RootPresentation->SetStringField(TEXT("styleTag"), Graph->StyleTag.ToString());
	RootPresentation->SetStringField(TEXT("enterCueTag"), Graph->EnterCueTag.ToString());
	RootPresentation->SetStringField(TEXT("exitCueTag"), Graph->ExitCueTag.ToString());
	Root->SetObjectField(TEXT("presentation"), RootPresentation);

	TArray<TSharedPtr<FJsonValue>> JsonNodes;
	for (UNKMDialogueEdGraphNode* Node : Nodes)
	{
		const TSharedRef<FJsonObject> JsonNode = MakeShared<FJsonObject>();
		JsonNode->SetStringField(TEXT("nodeId"), Node->NodeId.ToString());
		JsonNode->SetStringField(TEXT("type"), NodeTypeToString(Node->NodeType));
		switch (Node->NodeType)
		{
		case ENKMDialogueNodeType::Entry:
			if (!AddTargetField(*Node, UNKMDialogueEdGraphNode::NextPinName, TEXT("next"), JsonNode, OutError)) return false;
			break;
		case ENKMDialogueNodeType::Line:
		{
			if (Node->SpeakerId.IsNone() || Node->TextId.IsNone() || Node->SourceText.IsEmpty() || !Node->EmotionTag.IsValid())
			{
				OutError = FString::Printf(TEXT("Line '%s' requires speaker, text identity, source, and emotion."), *Node->NodeId.ToString());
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
			Presentation->SetStringField(TEXT("emotion"), Node->EmotionTag.ToString());
			if (Node->PresentationCueTag.IsValid())
			{
				Presentation->SetStringField(TEXT("presentationCue"), Node->PresentationCueTag.ToString());
			}
			if (Node->EnterMotionTag.IsValid())
			{
				Presentation->SetStringField(TEXT("enterMotion"), Node->EnterMotionTag.ToString());
			}
			Presentation->SetStringField(TEXT("textFormat"),
				Node->TextFormat == ENKMDialogueEditorTextFormat::RichText ? TEXT("RichText") : TEXT("Plain"));
			JsonNode->SetObjectField(TEXT("presentation"), Presentation);
			if (Node->VoiceAsset.IsValid())
			{
				JsonNode->SetStringField(TEXT("voiceAsset"), Node->VoiceAsset.ToString());
			}
			if (Node->MinimumDisplaySeconds > 0.0f)
			{
				JsonNode->SetNumberField(TEXT("minimumDisplaySeconds"), Node->MinimumDisplaySeconds);
			}
			if (!AddTargetField(*Node, UNKMDialogueEdGraphNode::NextPinName, TEXT("next"), JsonNode, OutError)) return false;
			break;
		}
		case ENKMDialogueNodeType::Branch:
		{
			if (Node->BranchCases.IsEmpty())
			{
				OutError = FString::Printf(TEXT("Branch '%s' requires at least one case."), *Node->NodeId.ToString());
				return false;
			}
			TSet<FName> CaseIds;
			TArray<TSharedPtr<FJsonValue>> JsonCases;
			for (const FNKMDialogueEditorBranchCase& BranchCase : Node->BranchCases)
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
				Condition->SetStringField(TEXT("source"), TEXT("TargetPlayerASC"));
				Condition->SetBoolField(TEXT("negate"), BranchCase.bNegate);
				if (BranchCase.ConditionType == ENKMDialogueEditorConditionType::GameplayTag)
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
				if (!AddTargetField(*Node, UNKMDialogueEdGraphNode::MakeCasePinName(BranchCase.CaseId),
					TEXT("target"), JsonCase, OutError)) return false;
				JsonCases.Add(MakeShared<FJsonValueObject>(JsonCase));
			}
			JsonNode->SetArrayField(TEXT("cases"), JsonCases);
			if (!AddTargetField(*Node, UNKMDialogueEdGraphNode::DefaultPinName,
				TEXT("default"), JsonNode, OutError)) return false;
			break;
		}
		case ENKMDialogueNodeType::Choice:
		{
			if (Node->Choices.Num() < 2)
			{
				OutError = FString::Printf(TEXT("Choice '%s' requires at least two options."), *Node->NodeId.ToString());
				return false;
			}
			TSet<FName> ChoiceIds;
			TArray<TSharedPtr<FJsonValue>> JsonChoices;
			for (const FNKMDialogueEditorChoice& Choice : Node->Choices)
			{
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
				if (!AddTargetField(*Node, UNKMDialogueEdGraphNode::MakeChoicePinName(Choice.ChoiceId),
					TEXT("target"), JsonChoice, OutError)) return false;
				JsonChoices.Add(MakeShared<FJsonValueObject>(JsonChoice));
			}
			JsonNode->SetArrayField(TEXT("choices"), JsonChoices);
			break;
		}
		case ENKMDialogueNodeType::Jump:
			if (!AddTargetField(*Node, UNKMDialogueEdGraphNode::TargetPinName, TEXT("target"), JsonNode, OutError)) return false;
			break;
		case ENKMDialogueNodeType::Action:
		{
			if (Node->ActionId.IsNone())
			{
				OutError = FString::Printf(TEXT("Action '%s' requires an ActionId."), *Node->NodeId.ToString());
				return false;
			}
			JsonNode->SetStringField(TEXT("actionId"), Node->ActionId.ToString());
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
			if (!AddTargetField(*Node, UNKMDialogueEdGraphNode::NextPinName, TEXT("next"), JsonNode, OutError)) return false;
			break;
		}
		case ENKMDialogueNodeType::SubDialogue:
			if (!Node->SubDialogueAsset.IsValid())
			{
				OutError = FString::Printf(TEXT("SubDialogue '%s' requires an asset."), *Node->NodeId.ToString());
				return false;
			}
			JsonNode->SetStringField(TEXT("asset"), Node->SubDialogueAsset.ToString());
			if (!AddTargetField(*Node, UNKMDialogueEdGraphNode::NextPinName, TEXT("next"), JsonNode, OutError)) return false;
			break;
		case ENKMDialogueNodeType::Return:
		case ENKMDialogueNodeType::End:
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

bool SNKMDialogueGraphEditor::LoadLayout(const FString& SourcePath, FString& OutWarning)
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

	TMap<FName, UNKMDialogueEdGraphNode*> NodesById;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(RawNode))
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
			if (UNKMDialogueEdGraphNode* const* Node = NodesById.Find(FName(*NodeId)))
			{
				(*Node)->NodePosX = FMath::RoundToInt(X);
				(*Node)->NodePosY = FMath::RoundToInt(Y);
			}
		}
	}
	return true;
}

bool SNKMDialogueGraphEditor::SaveLayout(FString& OutError) const
{
	if (!Graph.IsValid() || !CurrentSource.IsValid())
	{
		OutError = TEXT("No Dialogue graph is open.");
		return false;
	}

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("layoutVersion"), 1);
	Root->SetStringField(TEXT("dialogueId"), Graph->DialogueId.ToString());

	TArray<UNKMDialogueEdGraphNode*> Nodes;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(RawNode))
		{
			Nodes.Add(Node);
		}
	}
	Nodes.Sort([](const UNKMDialogueEdGraphNode& A, const UNKMDialogueEdGraphNode& B)
	{
		return A.NodeId.LexicalLess(B.NodeId);
	});

	TArray<TSharedPtr<FJsonValue>> LayoutNodes;
	for (const UNKMDialogueEdGraphNode* Node : Nodes)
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

FString SNKMDialogueGraphEditor::GetLayoutPath(const FString& SourcePath) const
{
	return FPaths::ChangeExtension(SourcePath, TEXT("layout.json"));
}

bool SNKMDialogueGraphEditor::ConfirmSaveOrDiscard(const FText& ActionText)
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

void SNKMDialogueGraphEditor::CaptureSavedState(const FString& SourceText)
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
			if (const UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(RawNode))
			{
				SavedLayoutPositions.Add(Node->NodeId, FIntPoint(Node->NodePosX, Node->NodePosY));
			}
		}
	}
	LastObservedSourceText = SourceText;
	bSemanticDirty = false;
	bLayoutDirty = false;
}

void SNKMDialogueGraphEditor::UpdateDirtyState()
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
		if (const UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(RawNode))
		{
			CurrentLayout.Add(Node->NodeId, FIntPoint(Node->NodePosX, Node->NodePosY));
		}
	}
	bLayoutDirty = CurrentLayout.OrderIndependentCompareEqual(SavedLayoutPositions) == false;
}

void SNKMDialogueGraphEditor::StartWatchingCurrentSource()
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
				this, &SNKMDialogueGraphEditor::HandleDirectoryChanged),
			DirectoryWatcherHandle))
	{
		WatchedDirectory.Reset();
		DirectoryWatcherHandle.Reset();
		SetStatus(TEXT("Dialogue opened, but external source watching is unavailable."), true);
	}
}

void SNKMDialogueGraphEditor::StopWatchingCurrentSource()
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

void SNKMDialogueGraphEditor::HandleDirectoryChanged(const TArray<FFileChangeData>& FileChanges)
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

void SNKMDialogueGraphEditor::ProcessExternalSourceChange()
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

bool SNKMDialogueGraphEditor::CompileDialogueSources(const bool bAllSources, FString& OutError)
{
	TArray<FNKMDialogueCompileOutput> Outputs;
	if (bAllSources)
	{
		if (!FNKMDialogueCompiler::CompileRuleSet(RuleSet, Outputs, OutError))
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
		FNKMDialogueCompileOutput& Output = Outputs.AddDefaulted_GetRef();
		if (!FNKMDialogueCompiler::CompileSource(
			RuleSet, CurrentSource->RuleIndex, CurrentSource->Path, Output, OutError))
		{
			return false;
		}
	}
	return FNKMDialogueLocalizationAdapter::Sync(RuleSet, Outputs, true, OutError);
}

const FNKMDialogueRule* SNKMDialogueGraphEditor::GetCurrentRule() const
{
	return CurrentSource.IsValid() && RuleSet.Rules.IsValidIndex(CurrentSource->RuleIndex)
		? &RuleSet.Rules[CurrentSource->RuleIndex]
		: nullptr;
}

void SNKMDialogueGraphEditor::SetStatus(const FString& Message, const bool bError)
{
	StatusMessage = Message;
	bStatusError = bError;
}

FText SNKMDialogueGraphEditor::GetStatusText() const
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

FSlateColor SNKMDialogueGraphEditor::GetStatusColor() const
{
	return bStatusError ? FSlateColor(FLinearColor(0.9f, 0.15f, 0.12f)) : FSlateColor::UseForeground();
}

bool SNKMDialogueGraphEditor::RebuildLocalizationIndex()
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

void SNKMDialogueGraphEditor::RefreshTranslationStatus(const bool bNotifyGraph)
{
	UNKMDialogueEdGraphNode::ClearLocalizationStatus();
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

	TArray<UNKMDialogueEdGraphNode*> LocalizedNodes;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(RawNode);
			Node && (Node->NodeType == ENKMDialogueNodeType::Line || Node->NodeType == ENKMDialogueNodeType::Choice))
		{
			LocalizedNodes.Add(Node);
		}
	}
	LocalizedNodes.Sort([](const UNKMDialogueEdGraphNode& A, const UNKMDialogueEdGraphNode& B)
	{
		return A.SourceOrder < B.SourceOrder;
	});

	int32 CompleteCount = 0;
	int32 TextCount = 0;
	int32 AttentionTextCount = 0;
	for (UNKMDialogueEdGraphNode* Node : LocalizedNodes)
	{
		TArray<FNKMDialogueTranslationStatus> Statuses;
		if (Node->NodeType == ENKMDialogueNodeType::Line)
		{
			Statuses.Add(bLocalizationIndexValid
				? FNKMDialogueTranslationStatusResolver::Resolve(LocalizationIndex,
					GetCurrentRule() ? GetCurrentRule()->LocalizationDomain : NAME_None,
					Node->TextId, Node->SourceText, *SelectedCulture)
				: FNKMDialogueTranslationStatus{ENKMDialogueTranslationStatus::NotIndexed, TEXT("index unavailable"), FString()});
		}
		else
		{
			for (const FNKMDialogueEditorChoice& Choice : Node->Choices)
			{
				Statuses.Add(bLocalizationIndexValid
					? FNKMDialogueTranslationStatusResolver::Resolve(LocalizationIndex,
						GetCurrentRule() ? GetCurrentRule()->LocalizationDomain : NAME_None,
						Choice.TextId, Choice.SourceText, *SelectedCulture)
					: FNKMDialogueTranslationStatus{ENKMDialogueTranslationStatus::NotIndexed, TEXT("index unavailable"), FString()});
			}
		}

		const FNKMDialogueTranslationStatus* FirstIssue = Statuses.FindByPredicate(
			[](const FNKMDialogueTranslationStatus& Status) { return Status.NeedsAttention(); });
		if (Statuses.IsEmpty())
		{
			continue;
		}
		int32 IssueCount = 0;
		for (const FNKMDialogueTranslationStatus& Status : Statuses)
		{
			IssueCount += Status.NeedsAttention() ? 1 : 0;
		}
		TextCount += Statuses.Num();
		CompleteCount += Statuses.Num() - IssueCount;
		AttentionTextCount += IssueCount;
		const FNKMDialogueTranslationStatus& DisplayStatus = FirstIssue ? *FirstIssue : Statuses[0];
		UNKMDialogueEdGraphNode::SetLocalizationStatus(
			Node,
			Node->NodeType == ENKMDialogueNodeType::Choice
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

FText SNKMDialogueGraphEditor::GetSelectedCultureText() const
{
	return FText::FromString(SelectedCulture.IsValid() ? *SelectedCulture : TEXT("No cultures"));
}

FText SNKMDialogueGraphEditor::GetTranslationSummaryText() const
{
	return FText::FromString(TranslationSummary);
}

TSharedRef<SWidget> SNKMDialogueGraphEditor::GenerateCultureOption(TSharedPtr<FString> Item) const
{
	return SNew(STextBlock).Text(FText::FromString(Item.IsValid() ? *Item : FString()));
}

void SNKMDialogueGraphEditor::HandleCultureChanged(
	TSharedPtr<FString> Item,
	const ESelectInfo::Type SelectInfo)
{
	SelectedCulture = Item;
	RefreshTranslationStatus();
}

FReply SNKMDialogueGraphEditor::HandleRefreshTranslationsClicked()
{
	RebuildLocalizationIndex();
	return FReply::Handled();
}

FReply SNKMDialogueGraphEditor::HandleNextTranslationIssueClicked()
{
	TranslationIssueNodes.RemoveAll([](const TWeakObjectPtr<UNKMDialogueEdGraphNode>& Node)
	{
		return !Node.IsValid();
	});
	if (!GraphEditor.IsValid() || TranslationIssueNodes.IsEmpty())
	{
		return FReply::Handled();
	}
	CurrentTranslationIssueIndex = (CurrentTranslationIssueIndex + 1) % TranslationIssueNodes.Num();
	if (UNKMDialogueEdGraphNode* Node = TranslationIssueNodes[CurrentTranslationIssueIndex].Get())
	{
		GraphEditor->JumpToNode(Node, false, true);
	}
	return FReply::Handled();
}

FReply SNKMDialogueGraphEditor::HandleFindNodeClicked()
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
	TArray<UNKMDialogueEdGraphNode*> Nodes;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		if (UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(RawNode))
		{
			Nodes.Add(Node);
		}
	}
	Nodes.Sort([](const UNKMDialogueEdGraphNode& Left, const UNKMDialogueEdGraphNode& Right)
	{
		return Left.SourceOrder < Right.SourceOrder;
	});
	auto Matches = [&Query](const UNKMDialogueEdGraphNode& Node)
	{
		FString Searchable = FString::Printf(TEXT("%s %s %s %s %s %s"),
			*Node.NodeId.ToString(), *Node.SpeakerId.ToString(), *Node.TextId.ToString(), *Node.SourceText,
			*Node.ActionId.ToString(), *Node.SubDialogueAsset.ToString());
		for (const FNKMDialogueEditorChoice& Choice : Node.Choices)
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

FReply SNKMDialogueGraphEditor::HandlePreviewPathClicked()
{
	if (!Graph.IsValid())
	{
		return FReply::Handled();
	}
	UNKMDialogueEdGraphNode* Current = nullptr;
	for (UEdGraphNode* RawNode : Graph->Nodes)
	{
		UNKMDialogueEdGraphNode* Candidate = Cast<UNKMDialogueEdGraphNode>(RawNode);
		if (Candidate && Candidate->NodeType == ENKMDialogueNodeType::Entry)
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
		case ENKMDialogueNodeType::Entry:
		case ENKMDialogueNodeType::Line:
		case ENKMDialogueNodeType::Action:
		case ENKMDialogueNodeType::SubDialogue:
			Current = GetLinkedTarget(*Current, UNKMDialogueEdGraphNode::NextPinName);
			break;
		case ENKMDialogueNodeType::Jump:
			Current = GetLinkedTarget(*Current, UNKMDialogueEdGraphNode::TargetPinName);
			break;
		case ENKMDialogueNodeType::Branch:
			Trace.Add(TEXT("     using DEFAULT branch for preview"));
			Current = GetLinkedTarget(*Current, UNKMDialogueEdGraphNode::DefaultPinName);
			break;
		case ENKMDialogueNodeType::Choice:
			if (!Current->Choices.IsEmpty())
			{
				Trace.Add(FString::Printf(TEXT("     choosing first option: %s"), *Current->Choices[0].ChoiceId.ToString()));
				Current = GetLinkedTarget(*Current, UNKMDialogueEdGraphNode::MakeChoicePinName(Current->Choices[0].ChoiceId));
			}
			else
			{
				Current = nullptr;
			}
			break;
		case ENKMDialogueNodeType::Return:
			Trace.Add(TEXT("RETURN: caller would resume after the SubDialogue node."));
			Current = nullptr;
			break;
		case ENKMDialogueNodeType::End:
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

FReply SNKMDialogueGraphEditor::HandleOpenLocalizationClicked()
{
	FName TextId;
	if (GraphEditor.IsValid())
	{
		for (UObject* Object : GraphEditor->GetSelectedNodes())
		{
			if (const UNKMDialogueEdGraphNode* Node = Cast<UNKMDialogueEdGraphNode>(Object))
			{
				TextId = Node->NodeType == ENKMDialogueNodeType::Line
					? Node->TextId
					: (Node->NodeType == ENKMDialogueNodeType::Choice && !Node->Choices.IsEmpty()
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

FReply SNKMDialogueGraphEditor::HandleRefreshClicked()
{
	RefreshSources(true);
	return FReply::Handled();
}

FReply SNKMDialogueGraphEditor::HandleNewClicked()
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
	if (!FNKMDialogueCompiler::BuildStarterSource(DialogueId, SourceText, Error))
	{
		SetStatus(Error, true);
		return FReply::Handled();
	}

	TStrongObjectPtr<UNKMDialogueScriptDataAsset> ValidationAsset(
		NewObject<UNKMDialogueScriptDataAsset>(GetTransientPackage()));
	TArray<FName> SpeakerIds;
	TArray<FNKMDialogueLocalizationSourceRecord> LocalizationRecords;
	if (!FNKMDialogueCompiler::ParseSource(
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
	const TSharedPtr<FNKMDialogueSourceItem>* CreatedItem = Sources.FindByPredicate(
		[&SourcePath](const TSharedPtr<FNKMDialogueSourceItem>& Item)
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

FReply SNKMDialogueGraphEditor::HandleReloadClicked()
{
	if (CurrentSource.IsValid()
		&& ConfirmSaveOrDiscard(LOCTEXT("ReloadSourceAction", "reloading the Dialogue JSON")))
	{
		OpenSource(CurrentSource, false);
	}
	return FReply::Handled();
}

FReply SNKMDialogueGraphEditor::HandleSaveClicked()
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

FReply SNKMDialogueGraphEditor::HandleCompileClicked()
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

FReply SNKMDialogueGraphEditor::HandleMigrateAllClicked()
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
	int32 TotalMigratedKeyCount = 0;
	for (const TSharedPtr<FNKMDialogueSourceItem>& Source : Sources)
	{
		FString SourceJson;
		FString MigratedJson;
		FString Error;
		int32 MigratedKeyCount = 0;
		if (!Source.IsValid() || !FFileHelper::LoadFileToString(SourceJson, *Source->Path)
			|| !UNKMDialogueEdGraphNode::MigrateLegacyChoiceTextIdsInJson(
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
			TStrongObjectPtr<UNKMDialogueScriptDataAsset> ValidationAsset(
				NewObject<UNKMDialogueScriptDataAsset>(GetTransientPackage()));
			TArray<FName> SpeakerIds;
			TArray<FNKMDialogueLocalizationSourceRecord> LocalizationRecords;
			if (!FNKMDialogueCompiler::ParseSource(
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
			TotalMigratedKeyCount += MigratedKeyCount;
		}
	}

	if (FilesToMigrate.IsEmpty())
	{
		SetStatus(FString::Printf(TEXT("Migration scan complete: %d source(s), no legacy Choice keys."), Sources.Num()));
		return FReply::Handled();
	}
	if (FMessageDialog::Open(
		EAppMsgType::YesNo,
		FText::Format(
			LOCTEXT(
				"ConfirmMigrateAllDialogueSources",
				"Migrate {0} legacy Choice localization key(s) in {1} Dialogue source file(s)? Recovery .bak files will be created before writing."),
			FText::AsNumber(TotalMigratedKeyCount),
			FText::AsNumber(FilesToMigrate.Num()))) != EAppReturnType::Yes)
	{
		SetStatus(TEXT("Dialogue migration cancelled."));
		return FReply::Handled();
	}

	FString Error;
	for (const FMigrationFile& File : FilesToMigrate)
	{
		if (!PrepareFileForWrite(File.Path, Error))
		{
			SetStatus(Error, true);
			return FReply::Handled();
		}
	}
	for (const FMigrationFile& File : FilesToMigrate)
	{
		const FString BackupPath = File.Path + TEXT(".bak");
		const FString TemporaryPath = File.Path + TEXT(".tmp");
		if (IFileManager::Get().Copy(*BackupPath, *File.Path, true, true) != COPY_OK
			|| !FFileHelper::SaveStringToFile(
				File.MigratedJson,
				*TemporaryPath,
				FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
			|| !IFileManager::Get().Move(*File.Path, *TemporaryPath, true, true))
		{
			IFileManager::Get().Delete(*TemporaryPath);
			SetStatus(FString::Printf(
				TEXT("Failed to migrate '%s'. Restore affected files from their .bak copies."),
				*File.Path), true);
			return FReply::Handled();
		}
	}

	if (!CompileDialogueSources(true, Error))
	{
		SetStatus(FString::Printf(
			TEXT("Migrated source keys, but compile/sync failed: %s. Recovery .bak files are available."),
			*Error), true);
		return FReply::Handled();
	}
	RefreshSources(false);
	SetStatus(FString::Printf(
		TEXT("Migrated %d legacy Choice key(s) in %d file(s); Dialogue assets and localization were rebuilt."),
		TotalMigratedKeyCount,
		FilesToMigrate.Num()));
	return FReply::Handled();
}

FReply SNKMDialogueGraphEditor::HandleCleanStaleAssetsClicked()
{
	TArray<FString> StaleObjectPaths;
	FString Error;
	if (!FNKMDialogueCompiler::FindStaleGeneratedAssets(RuleSet, StaleObjectPaths, Error))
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

FReply SNKMDialogueGraphEditor::HandleRestoreBackupClicked()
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

FReply SNKMDialogueGraphEditor::HandleUndoClicked()
{
	if (GEditor)
	{
		GEditor->UndoTransaction();
	}
	return FReply::Handled();
}

FReply SNKMDialogueGraphEditor::HandleRedoClicked()
{
	if (GEditor)
	{
		GEditor->RedoTransaction();
	}
	return FReply::Handled();
}

TSharedRef<ITableRow> SNKMDialogueGraphEditor::GenerateSourceRow(
	TSharedPtr<FNKMDialogueSourceItem> Item,
	const TSharedRef<STableViewBase>& OwnerTable) const
{
	FString RelativePath = Item.IsValid() ? Item->Path : FString();
	FPaths::MakePathRelativeTo(RelativePath, *FPaths::ProjectDir());
	return SNew(STableRow<TSharedPtr<FNKMDialogueSourceItem>>, OwnerTable)
	[
		SNew(STextBlock)
		.Text(FText::FromString(RelativePath))
		.ToolTipText(FText::FromString(Item.IsValid() ? Item->Path : FString()))
	];
}

void SNKMDialogueGraphEditor::HandleSourceDoubleClicked(TSharedPtr<FNKMDialogueSourceItem> Item)
{
	OpenSource(Item);
}

#undef LOCTEXT_NAMESPACE
