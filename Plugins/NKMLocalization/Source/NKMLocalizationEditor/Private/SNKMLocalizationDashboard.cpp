#include "SNKMLocalizationDashboard.h"
#include "SNKMUITextMigration.h"
#include "SNKMTextAuthoring.h"

#include "DesktopPlatformModule.h"
#include "Editor.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "IDesktopPlatform.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/Culture.h"
#include "Internationalization/StringTableCoreFwd.h"
#include "Internationalization/Text.h"
#include "Internationalization/TextLocalizationManager.h"
#include "ITranslationEditor.h"
#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "ISourceControlState.h"
#include "LocalizationConfigurationScript.h"
#include "LocalizationSettings.h"
#include "LocalizationTargetTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Misc/ScopedSlowTask.h"
#include "NKMLocalizationOneClickPipeline.h"
#include "NKMLocalizationPipelineRunner.h"
#include "NKMLocalizationPathConfigurator.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationSourceReader.h"
#include "NKMLocalizationSourceWriter.h"
#include "NKMLocalizationTargetManager.h"
#include "NKMLocalizationTextIndex.h"
#include "NKMLocalizationPublishTransaction.h"
#include "NKMLocalizationValidator.h"
#include "NKMGameplayTextCsvAuditor.h"
#include "NKMStringTableSynchronizer.h"
#include "NKMTextRef.h"
#include "NKMTextBindingMigrator.h"
#include "NKMTextBindingCoverageValidator.h"
#include "NKMTextBindingReconciler.h"
#include "NKMTranslationStatusAnalyzer.h"
#include "PortableObjectFormatDOM.h"
#include "PortableObjectPipeline.h"
#include "SourceControlOperations.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SNKMLocalizationDashboard"

namespace
{
	FString DiagnosticsToString(const FNKMLocalizationResult& Result)
	{
		TArray<FString> Lines;
		for (const FNKMLocalizationDiagnostic& Diagnostic : Result.Diagnostics)
		{
			Lines.Add(Diagnostic.ToString());
		}
		return FString::Join(Lines, TEXT("\n"));
	}

	TSharedRef<SWidget> HeaderCell(const FText& Text, float Width)
	{
		return SNew(SBox).WidthOverride(Width).Padding(4.0f)[SNew(STextBlock).Text(Text)];
	}

	bool IsNKMTarget(const ULocalizationTarget* Target)
	{
		return Target && Target->Settings.Name == GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName;
	}

	FString GetTargetArtifactPath(const ULocalizationTarget* Target, const FString& Culture, const FString& Extension)
	{
		if (!IsNKMTarget(Target))
		{
			if (Extension == TEXT("po")) return LocalizationConfigurationScript::GetDefaultPOPath(Target, Culture);
			if (Extension == TEXT("locres")) return LocalizationConfigurationScript::GetLocResPath(Target, Culture);
		}

		const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
		return FPaths::ConvertRelativePathToFull(
			FPaths::ProjectDir() / Settings->GetNormalizedLocalizationTargetRoot() / Culture /
			(Settings->LocalizationTargetName + TEXT(".") + Extension));
	}

	FString GetTargetManifestPath(const ULocalizationTarget* Target)
	{
		if (!IsNKMTarget(Target)) return LocalizationConfigurationScript::GetManifestPath(Target);

		const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
		return FPaths::ConvertRelativePathToFull(
			FPaths::ProjectDir() / Settings->GetNormalizedLocalizationTargetRoot() /
			(Settings->LocalizationTargetName + TEXT(".manifest")));
	}

	FString GetTargetArchivePath(const ULocalizationTarget* Target, const FString& Culture)
	{
		if (!IsNKMTarget(Target)) return LocalizationConfigurationScript::GetArchivePath(Target, Culture);

		const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
		return FPaths::ConvertRelativePathToFull(
			FPaths::ProjectDir() / Settings->GetNormalizedLocalizationTargetRoot() / Culture /
			(Settings->LocalizationTargetName + TEXT(".archive")));
	}

	struct FArtifactProbe
	{
		bool bExists = false;
		bool bRecoveredByDirectRead = false;
		int64 Size = INDEX_NONE;
	};

	FArtifactProbe ProbeArtifact(const FString& Path)
	{
		FArtifactProbe Probe;
		const int64 CachedSize = IFileManager::Get().FileSize(*Path);
		IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
		Probe.bExists = PlatformFile.FileExists(*Path);
		Probe.Size = Probe.bExists ? PlatformFile.FileSize(*Path) : INDEX_NONE;
		Probe.bRecoveredByDirectRead = CachedSize <= 0 && Probe.Size > 0;
		return Probe;
	}

	bool PrepareLocalizationFileForWrite(const FString& Path, FString& OutError)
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
		OutError = FString::Printf(TEXT("'%s' is read-only. Check it out before saving."), *Path);
		return false;
	}
}

void SNKMLocalizationDashboard::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
			[
				SNew(SButton).Text(LOCTEXT("OverviewTab", "Overview")).OnClicked(this, &SNKMLocalizationDashboard::SelectTab, 0)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
			[
				SNew(SButton).Text(LOCTEXT("TextsTab", "Texts")).OnClicked(this, &SNKMLocalizationDashboard::SelectTab, 1)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
			[
				SNew(SButton).Text(LOCTEXT("SetupTab", "Setup Wizard")).OnClicked(this, &SNKMLocalizationDashboard::SelectTab, 2)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("AdvancedTab", "Advanced")).OnClicked(this, &SNKMLocalizationDashboard::SelectTab, 3)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)
			[
				SNew(SButton).Text(LOCTEXT("UITextMigration", "UI Text Migration"))
				.OnClicked_Lambda([]() { OpenNKMUITextMigration(); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)
			[
				SNew(SButton).Text(LOCTEXT("DataTextAuthoring", "Data Text Authoring"))
				.OnClicked_Lambda([]() { OpenNKMTextAuthoring(); return FReply::Handled(); })
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f).Padding(8.0f, 0.0f)
		[
			SAssignNew(TabSwitcher, SWidgetSwitcher)
			.WidgetIndex(ActiveTabIndex)
			+ SWidgetSwitcher::Slot()[BuildOverviewTab()]
			+ SWidgetSwitcher::Slot()[SNew(SBox).IsEnabled_Lambda([this]() { return !bPipelineRunning; })[BuildSourceTab()]]
			+ SWidgetSwitcher::Slot()[SNew(SBox).IsEnabled_Lambda([this]() { return !bPipelineRunning; })[BuildSetupTab()]]
			+ SWidgetSwitcher::Slot()[SNew(SBox).IsEnabled_Lambda([this]() { return !bPipelineRunning; })[BuildAdvancedTab()]]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8.0f)
		[
			SNew(SBorder)
			.Padding(6.0f)
			[
				SAssignNew(StatusText, STextBlock)
				.Text(LOCTEXT("Ready", "Ready."))
				.AutoWrapText(true)
			]
		]
	];
	PreviousPreviewLanguage = FTextLocalizationManager::Get().GetConfiguredGameLocalizationPreviewLanguage();
	LoadSetupFields();
	RefreshSourceFiles();
	RefreshDashboard();
}

TSharedRef<SWidget> SNKMLocalizationDashboard::BuildSourceTab()
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	const FString ExampleTableId = Settings->TableIdPrefix.IsEmpty() ? TEXT("Game.Items") : Settings->TableIdPrefix + TEXT(".Items");
	const TSharedRef<SWidget> SourceEditor = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[SNew(STextBlock).Text(LOCTEXT("SourcePath", "Source"))]
			+ SHorizontalBox::Slot().FillWidth(1.0f)[SAssignNew(SourcePathTextBox, SEditableTextBox).HintText_Lambda([]() { return FText::FromString(GetDefault<UNKMLocalizationSettings>()->GetNormalizedAuthoringSourceRoot() / TEXT("MainMenu.json")); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0, 0, 0)[SNew(SButton).Text(LOCTEXT("Browse", "Browse...")).OnClicked(this, &SNKMLocalizationDashboard::BrowseSource)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)[SNew(SButton).Text(LOCTEXT("Load", "Load")).OnClicked(this, &SNKMLocalizationDashboard::LoadSource)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SExpandableArea)
			.InitiallyCollapsed(true)
			.HeaderContent()[SNew(STextBlock).Text(LOCTEXT("SimpleSourceOptions", "Advanced source format options"))]
			.BodyContent()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[SNew(STextBlock).Text(LOCTEXT("DefaultTable", "CSV/Simple JSON Table"))]
				+ SHorizontalBox::Slot().FillWidth(0.35f)[SAssignNew(DefaultTableIdTextBox, SEditableTextBox).HintText(FText::FromString(ExampleTableId))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 6, 0)[SNew(STextBlock).Text(LOCTEXT("DefaultAsset", "Asset"))]
				+ SHorizontalBox::Slot().FillWidth(0.65f)[SAssignNew(DefaultAssetPathTextBox, SEditableTextBox).HintText(FText::FromString(Settings->MakeConventionalTablePackagePath(FName(*ExampleTableId))))]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(SExpandableArea)
			.InitiallyCollapsed(true)
			.HeaderContent()[SNew(STextBlock).Text(LOCTEXT("DynamicTextFormatGuide", "Dynamic text format guide"))]
			.BodyContent()
			[
				SNew(STextBlock)
				.Text(LOCTEXT(
					"DynamicTextFormatGuideBody",
					"Named text (player name/input): {PlayerName}, {Input}\n"
					"Plural: {Count} {Count}|plural(one=item,other=items)\n"
					"Gender (masculine, feminine, optional neuter): {Gender}|gender(he,she,they)\n"
					"At runtime, call Format Text Reference and supply matching typed arguments."))
				.AutoWrapText(true)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[HeaderCell(LOCTEXT("TableHeader", "Table"), 170.0f)]
			+ SHorizontalBox::Slot().AutoWidth()[HeaderCell(LOCTEXT("KeyHeader", "Key"), 300.0f)]
			+ SHorizontalBox::Slot().FillWidth(0.65f)[SNew(SBox).Padding(4.0f)[SNew(STextBlock).Text(LOCTEXT("SourceHeader", "Native Source"))]]
			+ SHorizontalBox::Slot().FillWidth(0.35f)[SNew(SBox).Padding(4.0f)[SNew(STextBlock).Text(LOCTEXT("CommentHeader", "Comment"))]]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		[
			SAssignNew(SourceList, SListView<TSharedPtr<FNKMSourceEditorRow>>)
			.ListItemsSource(&SourceRows)
			.SelectionMode(ESelectionMode::Multi)
			.OnGenerateRow(this, &SNKMLocalizationDashboard::GenerateSourceRow)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(LOCTEXT("AddEntry", "Add Entry")).OnClicked(this, &SNKMLocalizationDashboard::AddEntry)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).Text(LOCTEXT("RemoveEntry", "Remove Selected")).OnClicked(this, &SNKMLocalizationDashboard::RemoveSelectedEntries)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[SNew(SButton).Text(LOCTEXT("Validate", "Validate")).OnClicked(this, &SNKMLocalizationDashboard::ValidateSource)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).Text(LOCTEXT("PreviewDiff", "Preview Diff")).OnClicked(this, &SNKMLocalizationDashboard::PreviewDiff)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).Text(LOCTEXT("Save", "Save JSON")).OnClicked(this, &SNKMLocalizationDashboard::SaveSource)]
		];

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
		[
			SNew(SBox)
			.WidthOverride(240.0f)
			[
				SNew(SBorder)
				.Padding(6.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(LOCTEXT("RegisteredSources", "Registered Sources"))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton)
							.Text(LOCTEXT("RefreshSources", "Refresh"))
							.OnClicked(this, &SNKMLocalizationDashboard::RefreshSourceExplorer)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 2)
					[
						SAssignNew(SourceRootTextBox, SEditableTextBox)
						.Text(FText::FromString(Settings->GetNormalizedAuthoringSourceRoot()))
						.HintText(FText::FromString(UNKMLocalizationSettings::GetDefaultAuthoringSourceRoot()))
						.ToolTipText(LOCTEXT("SourceRootHelp", "Project-relative folder scanned for localization source files (*.json, *.csv). Press Enter or Apply to save it to DefaultGame.ini."))
						.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type CommitType)
						{
							if (CommitType == ETextCommit::OnEnter) ApplySourceRoot();
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(LOCTEXT("BrowseSourceRoot", "Browse...")).OnClicked(this, &SNKMLocalizationDashboard::BrowseSourceRoot)]
						+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)[SNew(SButton).Text(LOCTEXT("ApplySourceRoot", "Apply")).OnClicked(this, &SNKMLocalizationDashboard::ApplySourceRoot)]
						+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)[SNew(SButton).Text(LOCTEXT("ResetSourceRoot", "Default")).OnClicked(this, &SNKMLocalizationDashboard::ResetSourceRoot)]
					]
					+ SVerticalBox::Slot().FillHeight(1.0f)
					[
						SAssignNew(SourceFileList, SListView<TSharedPtr<FNKMSourceFileRow>>)
						.ListItemsSource(&SourceFiles)
						.SelectionMode(ESelectionMode::Single)
						.OnGenerateRow(this, &SNKMLocalizationDashboard::GenerateSourceFileRow)
						.OnSelectionChanged(this, &SNKMLocalizationDashboard::OnSourceFileSelected)
					]
				]
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(0.7f)[SourceEditor]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8)[SNew(STextBlock).Text(LOCTEXT("DirectDataTexts", "DataTable FText (read-only; edit CSV/Sheet, reimport and save). Click the source location to open the table."))]
			+ SVerticalBox::Slot().FillHeight(0.3f)
			[
				SAssignNew(DataTableList, SListView<TSharedPtr<FNKMTextIndexRow>>)
				.ListItemsSource(&DataTableRows)
				.OnGenerateRow(this, &SNKMLocalizationDashboard::GenerateIndexRow)
			]
		];
}

TSharedRef<SWidget> SNKMLocalizationDashboard::BuildOverviewTab()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SBorder)
			.Padding(10.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("OverviewTitle", "Localization Overview"))]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
					[
						SNew(STextBlock).Text(LOCTEXT("GameTargetLabel", "Game Target"))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SAssignNew(GameTargetComboBox, SComboBox<TSharedPtr<FNKMGameTargetRow>>)
						.OptionsSource(&GameTargets)
						.OnGenerateWidget(this, &SNKMLocalizationDashboard::GenerateGameTargetOption)
						.OnSelectionChanged(this, &SNKMLocalizationDashboard::OnGameTargetSelected)
						[
							SNew(STextBlock)
							.Text_Lambda([this]()
							{
								return FText::FromString(SelectedGameTarget.IsValid() ? SelectedGameTarget->Name : TEXT("No Game Target"));
							})
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SAssignNew(OverviewSummaryText, STextBlock).AutoWrapText(true)]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("OneClickPipeline", "Build All Localization"))
				.IsEnabled_Lambda([this]() { return !bPipelineRunning && IsNKMTargetSelected(); })
				.OnClicked(this, &SNKMLocalizationDashboard::RunOneClickPipeline)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[SNew(SButton).Text(LOCTEXT("RefreshOverview", "Refresh Overview")).OnClicked(this, &SNKMLocalizationDashboard::RefreshDashboard)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)[SNew(SButton).Text(LOCTEXT("RecoverInterrupted", "Recover Interrupted Run"))
				.ToolTipText(LOCTEXT("RecoverInterruptedTip", "Restore only recorded interrupted outputs. External/unknown edits are retained and reported."))
				.IsEnabled_Lambda([this]() { return !bPipelineRunning && IsNKMTargetSelected(); }).OnClicked_Lambda([this]()
				{ FString Error; const bool bOK = FNKMLocalizationTargetLock::Recover(Error); RefreshDashboard();
					SetStatus(bOK ? TEXT("Interrupted publication recovery completed.") : Error); return FReply::Handled(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)
			[
				SNew(SButton)
				.Text(LOCTEXT("CancelBuildAll", "Cancel after stage"))
				.IsEnabled_Lambda([this]() { return bPipelineRunning && OneClickPipelineTask.IsValid(); })
				.OnClicked(this, &SNKMLocalizationDashboard::CancelOneClickPipeline)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[SNew(SButton).Text(LOCTEXT("OpenSetup", "Open Setup Wizard")).OnClicked(this, &SNKMLocalizationDashboard::SelectTab, 2)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SVerticalBox)
			.Visibility_Lambda([this]() { return bHasPipelineProgress ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SProgressBar)
				.Percent_Lambda([this]() { return TOptional<float>(PipelineProgressFraction); })
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return FText::FromString(PipelineProgressMessage); })
				.AutoWrapText(true)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("CulturesTitle", "Supported languages and translation progress"))]
		+ SVerticalBox::Slot().FillHeight(0.45f).Padding(0, 4, 0, 8)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.14f)[SNew(SBox).Padding(4.0f)[SNew(STextBlock).Text(LOCTEXT("Culture", "Culture"))]]
				+ SHorizontalBox::Slot().FillWidth(0.22f)[SNew(SBox).Padding(4.0f)[SNew(STextBlock).Text(LOCTEXT("Progress", "Translation"))]]
				+ SHorizontalBox::Slot().FillWidth(0.25f)[SNew(SBox).Padding(4.0f)[SNew(STextBlock).Text(LOCTEXT("POStatus", "PO Issues"))]]
				+ SHorizontalBox::Slot().FillWidth(0.23f)[SNew(SBox).Padding(4.0f)[SNew(STextBlock).Text(LOCTEXT("LocResStatus", "LocRes"))]]
				+ SHorizontalBox::Slot().FillWidth(0.09f)[SNew(SBox).Padding(4.0f)[SNew(STextBlock).Text(LOCTEXT("EditorHeader", "Editor"))]]
				+ SHorizontalBox::Slot().FillWidth(0.07f)[SNew(SBox).Padding(4.0f)[SNew(STextBlock).Text(LOCTEXT("PreviewHeader", "Preview"))]]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				SAssignNew(TranslationList, SListView<TSharedPtr<FNKMTranslationStatusRow>>)
				.ListItemsSource(&TranslationRows)
				.OnGenerateRow(this, &SNKMLocalizationDashboard::GenerateTranslationRow)
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("CollectedTextsTitle", "Collected texts"))]
		+ SVerticalBox::Slot().FillHeight(0.55f).Padding(0, 4, 0, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.18f)[HeaderCell(LOCTEXT("IndexNamespace", "Namespace"), 180.0f)]
				+ SHorizontalBox::Slot().FillWidth(0.24f)[HeaderCell(LOCTEXT("IndexKey", "Key"), 240.0f)]
				+ SHorizontalBox::Slot().FillWidth(0.36f)[SNew(SBox).Padding(4.0f)[SNew(STextBlock).Text(LOCTEXT("IndexSource", "Native source"))]]
				+ SHorizontalBox::Slot().FillWidth(0.10f)[SNew(SBox).Padding(4.0f)[SNew(STextBlock).Text(LOCTEXT("IndexOrigin", "Origin"))]]
				+ SHorizontalBox::Slot().FillWidth(0.12f)[SNew(SBox).Padding(4.0f)[SNew(STextBlock).Text(LOCTEXT("IndexFile", "Source file"))]]
			]
			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				SAssignNew(IndexList, SListView<TSharedPtr<FNKMTextIndexRow>>)
				.ListItemsSource(&IndexRows)
				.OnGenerateRow(this, &SNKMLocalizationDashboard::GenerateIndexRow)
			]
		];
}

TSharedRef<SWidget> SNKMLocalizationDashboard::BuildSetupTab()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("SetupTitle", "Localization Setup Wizard"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Text(LOCTEXT("SetupDescription", "Configure the target in order. Existing advanced binding settings are preserved."))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SAssignNew(SetupStepText, STextBlock)
				.Text_Lambda([this]()
				{
					static const FText Names[] = {
						LOCTEXT("SetupStepIdentity", "Step 1 of 3 — Project identity"),
						LOCTEXT("SetupStepCultures", "Step 2 of 3 — Languages"),
						LOCTEXT("SetupStepStorage", "Step 3 of 3 — Storage and apply")};
					return Names[FMath::Clamp(SetupStep, 0, 2)];
				})
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		[
			SNew(SBorder)
			.Padding(12.0f)
			[
				SAssignNew(SetupSwitcher, SWidgetSwitcher)
				.WidgetIndex(SetupStep)
				+ SWidgetSwitcher::Slot()
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("TargetNameLabel", "Unreal Localization Target"))]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 12)
					[
						SAssignNew(SetupTargetNameTextBox, SEditableTextBox)
						.ToolTipText(LOCTEXT("TargetNameHelp", "Letters, digits, and underscores only. This is also the PO, archive, and LocRes filename."))
					]
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("TablePrefixLabel", "String Table namespace prefix"))]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 12)
					[
						SAssignNew(SetupTablePrefixTextBox, SEditableTextBox)
						.ToolTipText(LOCTEXT("TablePrefixHelp", "For example, Ter allows table names such as Ter.Dialogue and Ter.UI."))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("IdentityExplanation", "These names form stable localization identities. Change them only before production content depends on them."))
						.AutoWrapText(true)
					]
				]
				+ SWidgetSwitcher::Slot()
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("NativeCultureLabel", "Native language"))]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 12)
					[
						SAssignNew(SetupNativeCultureTextBox, SEditableTextBox)
						.ToolTipText(LOCTEXT("NativeCultureHelp", "Use an Unreal culture code such as ko, en, ja, or pt-BR."))
					]
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("SupportedCulturesLabel", "Supported languages (comma separated)"))]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 12)
					[
						SAssignNew(SetupCulturesTextBox, SEditableTextBox)
						.ToolTipText(LOCTEXT("SupportedCulturesHelp", "The native language is placed first automatically. Example: ko, en, ja"))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(LOCTEXT("CultureExplanation", "Each language receives its own PO, archive, and compiled LocRes. Unsupported or duplicate codes are rejected before files change."))
						.AutoWrapText(true)
					]
				]
				+ SWidgetSwitcher::Slot()
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("StringTableRootLabel", "Generated String Table asset folder"))]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 12)
					[
						SAssignNew(SetupStringTableRootTextBox, SEditableTextBox)
						.ToolTipText(LOCTEXT("StringTableRootHelp", "Must be a /Game package folder. Generated String Table assets are stored here."))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text_Lambda([this]()
						{
							const FString Target = SetupTargetNameTextBox.IsValid() ? SetupTargetNameTextBox->GetText().ToString() : TEXT("NKMText");
							return FText::FromString(FString::Printf(
								TEXT("Authoring sources: %s\nUnreal target output: Content/Ter/Localization/Targets/%s\n\nApply synchronizes Unreal Localization Dashboard, gather configs, cook cultures, and runtime localization paths."),
								*GetDefault<UNKMLocalizationSettings>()->GetNormalizedAuthoringSourceRoot(),
								*Target));
						})
						.AutoWrapText(true)
					]
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("SetupBack", "Back"))
				.IsEnabled_Lambda([this]() { return SetupStep > 0; })
				.OnClicked(this, &SNKMLocalizationDashboard::PreviousSetupStep)
			]
			+ SHorizontalBox::Slot().FillWidth(1.0f)
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
			[
				SNew(SButton)
				.Text(LOCTEXT("SetupNext", "Next"))
				.Visibility_Lambda([this]() { return SetupStep < 2 ? EVisibility::Visible : EVisibility::Collapsed; })
				.OnClicked(this, &SNKMLocalizationDashboard::NextSetupStep)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("SetupApply", "Apply Setup"))
				.Visibility_Lambda([this]() { return SetupStep == 2 ? EVisibility::Visible : EVisibility::Collapsed; })
				.OnClicked(this, &SNKMLocalizationDashboard::ApplySetupWizard)
			]
		];
}

TSharedRef<SWidget> SNKMLocalizationDashboard::BuildAdvancedTab()
{
	return SNew(SScrollBox)
		+ SScrollBox::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("AdvancedTitle", "Advanced tools"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 12)[SNew(STextBlock).Text(LOCTEXT("AdvancedDescription", "Use these controls for manual pipeline recovery, binding reconciliation, migration, and CSV auditing."))]
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("ManualPipelineTitle", "Manual pipeline"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 12)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(LOCTEXT("Sync", "Save + Sync + Gather/Export")).OnClicked(this, &SNKMLocalizationDashboard::SyncSource)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).Text(LOCTEXT("GatherExport", "Gather + Export PO")).OnClicked(this, &SNKMLocalizationDashboard::RunPipeline, FString(TEXT("GatherExport")))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).Text(LOCTEXT("ImportCompile", "Import + Compile")).OnClicked(this, &SNKMLocalizationDashboard::RunPipeline, FString(TEXT("ImportCompile")))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).Text(LOCTEXT("Verify", "Verify")).OnClicked(this, &SNKMLocalizationDashboard::RunPipeline, FString(TEXT("Verify")))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[SNew(SButton).Text(LOCTEXT("RestoreGamePreview", "Restore Game Preview")).OnClicked(this, &SNKMLocalizationDashboard::RestoreCulture)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[SNew(SSeparator)]
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(LOCTEXT("BindingToolsTitle", "Gameplay text bindings"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 12)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)[SNew(STextBlock).Text(LOCTEXT("BindingProfile", "Binding Profile"))]
				+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(BindingProfileTextBox, SEditableTextBox).MinDesiredWidth(130.0f).HintText(LOCTEXT("BindingProfileHint", "Items"))]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 6, 0)[SNew(STextBlock).Text(LOCTEXT("RecordCsv", "Record CSV (optional)"))]
				+ SHorizontalBox::Slot().FillWidth(1.0f)[SAssignNew(RecordCsvPathTextBox, SEditableTextBox).HintText(LOCTEXT("RecordCsvHint", "Empty uses the profile's configured provider"))]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).Text(LOCTEXT("BrowseRecordCsv", "Browse...")) .OnClicked(this, &SNKMLocalizationDashboard::BrowseRecordCsv)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).Text(LOCTEXT("ReconcileRecords", "Reconcile")) .OnClicked(this, &SNKMLocalizationDashboard::ReconcileBoundRecords)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).Text(LOCTEXT("ValidateCoverage", "Coverage")) .OnClicked(this, &SNKMLocalizationDashboard::ValidateBindingCoverage)]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(SButton).Text(LOCTEXT("MigrateBindings", "Migrate Bound Texts")).OnClicked(this, &SNKMLocalizationDashboard::MigrateBindingTexts)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).Text(LOCTEXT("ApplyPaths", "Reapply Project Settings")).OnClicked(this, &SNKMLocalizationDashboard::ApplyPathSettings)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)[SNew(SButton).Text(LOCTEXT("AuditCsv", "Audit Gameplay CSV...")).OnClicked(this, &SNKMLocalizationDashboard::AuditGameplayCsv)]
			]
		];
}

TSharedRef<ITableRow> SNKMLocalizationDashboard::GenerateSourceRow(
	TSharedPtr<FNKMSourceEditorRow> Item,
	const TSharedRef<STableViewBase>& OwnerTable)
{
	return SNew(STableRow<TSharedPtr<FNKMSourceEditorRow>>, OwnerTable)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(170.0f).Padding(4)[SNew(STextBlock).Text(FText::FromString(Item->TableId))]]
		+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(300.0f).Padding(2)[SNew(SEditableTextBox).Text(FText::FromString(Item->Key)).OnTextChanged_Lambda([this](const FText&) { bIsDirty = true; }).OnTextCommitted_Lambda([Item](const FText& Text, ETextCommit::Type) { Item->Key = Text.ToString(); })]]
		+ SHorizontalBox::Slot().FillWidth(0.65f)[SNew(SBox).Padding(2)[SNew(SEditableTextBox).Text(FText::FromString(Item->SourceString)).OnTextChanged_Lambda([this](const FText&) { bIsDirty = true; }).OnTextCommitted_Lambda([Item](const FText& Text, ETextCommit::Type) { Item->SourceString = Text.ToString(); })]]
		+ SHorizontalBox::Slot().FillWidth(0.35f)[SNew(SBox).Padding(2)[SNew(SEditableTextBox)
			.Text(FText::FromString(Item->MetaData.FindRef(TEXT("Comment"))))
			.OnTextChanged_Lambda([this](const FText&) { bIsDirty = true; })
			.OnTextCommitted_Lambda([Item](const FText& Text, ETextCommit::Type)
			{
				const FString Comment = Text.ToString();
				if (Comment.IsEmpty()) Item->MetaData.Remove(TEXT("Comment"));
				else Item->MetaData.Add(TEXT("Comment"), Comment);
			})]]
	];
}

TSharedRef<ITableRow> SNKMLocalizationDashboard::GenerateSourceFileRow(
	TSharedPtr<FNKMSourceFileRow> Item,
	const TSharedRef<STableViewBase>& OwnerTable)
{
	return SNew(STableRow<TSharedPtr<FNKMSourceFileRow>>, OwnerTable)
	[
		SNew(SBox)
		.Padding(4.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Item->RelativePath))
			.ToolTipText(FText::FromString(Item->AbsolutePath))
		]
	];
}

TSharedRef<SWidget> SNKMLocalizationDashboard::GenerateGameTargetOption(
	TSharedPtr<FNKMGameTargetRow> Item) const
{
	return SNew(STextBlock).Text(FText::FromString(Item.IsValid() ? Item->Name : FString()));
}

TSharedRef<ITableRow> SNKMLocalizationDashboard::GenerateTranslationRow(
	TSharedPtr<FNKMTranslationStatusRow> Item,
	const TSharedRef<STableViewBase>& OwnerTable)
{
	return SNew(STableRow<TSharedPtr<FNKMTranslationStatusRow>>, OwnerTable)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.14f)[SNew(SBox).Padding(4)[SNew(STextBlock).Text(FText::FromString(Item->Culture))]]
		+ SHorizontalBox::Slot().FillWidth(0.22f)[SNew(SBox).Padding(4)[SNew(STextBlock).Text(FText::FromString(Item->ProgressStatus)).ToolTipText(FText::FromString(Item->ArtifactToolTip))]]
		+ SHorizontalBox::Slot().FillWidth(0.25f)[SNew(SBox).Padding(4)[SNew(STextBlock).Text(FText::FromString(Item->POStatus)).ToolTipText(FText::FromString(Item->ArtifactToolTip))]]
		+ SHorizontalBox::Slot().FillWidth(0.23f)[SNew(SBox).Padding(4)[SNew(STextBlock).Text(FText::FromString(Item->LocResStatus)).ToolTipText(FText::FromString(Item->ArtifactToolTip))]]
		+ SHorizontalBox::Slot().FillWidth(0.09f)[SNew(SBox).Padding(2)[SNew(SButton).Text(LOCTEXT("OpenTranslationEditor", "Edit")).OnClicked(this, &SNKMLocalizationDashboard::OpenTranslationEditor, Item->Culture)]]
		+ SHorizontalBox::Slot().FillWidth(0.07f)[SNew(SBox).Padding(2)[SNew(SButton).Text(LOCTEXT("PreviewCulture", "Preview")).OnClicked(this, &SNKMLocalizationDashboard::PreviewCulture, Item->Culture)]]
	];
}

TSharedRef<ITableRow> SNKMLocalizationDashboard::GenerateIndexRow(
	TSharedPtr<FNKMTextIndexRow> Item,
	const TSharedRef<STableViewBase>& OwnerTable)
{
	return SNew(STableRow<TSharedPtr<FNKMTextIndexRow>>, OwnerTable)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.18f)[SNew(SBox).Padding(4)[SNew(STextBlock).Text(FText::FromString(Item->Namespace))]]
		+ SHorizontalBox::Slot().FillWidth(0.24f)[SNew(SBox).Padding(4)[SNew(STextBlock).Text(FText::FromString(Item->Key))]]
		+ SHorizontalBox::Slot().FillWidth(0.36f)[SNew(SBox).Padding(4)[SNew(STextBlock).Text(FText::FromString(Item->SourceString))]]
		+ SHorizontalBox::Slot().FillWidth(0.10f)[SNew(SBox).Padding(4)[SNew(STextBlock).Text(FText::FromString(Item->Origin))]]
		+ SHorizontalBox::Slot().FillWidth(0.12f)
		[
			SNew(SButton).Text(FText::FromString(Item->SourcePath)).ToolTipText(FText::FromString(Item->SourcePath))
			.IsEnabled(!Item->AssetPath.IsEmpty())
			.OnClicked_Lambda([Item]()
			{
				const FString ObjectPath = Item->AssetPath + TEXT(".") + FPaths::GetBaseFilename(Item->AssetPath);
				if (GEditor) { if (UObject* Asset = LoadObject<UObject>(nullptr, *ObjectPath)) { GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Asset); } }
				return FReply::Handled();
			})
		]
	];
}

FReply SNKMLocalizationDashboard::OpenTranslationEditor(FString Culture)
{
	ULocalizationTarget* Target = GetSelectedGameTarget();
	if (!Target || !Target->Settings.SupportedCulturesStatistics.IsValidIndex(Target->Settings.NativeCultureIndex))
	{
		SetStatus(TEXT("The selected Game Target has no valid native culture."));
		return FReply::Handled();
	}
	const FString NativeCulture = Target->Settings.SupportedCulturesStatistics[Target->Settings.NativeCultureIndex].CultureName;
	const FString ManifestPath = GetTargetManifestPath(Target);
	const FString NativeArchivePath = GetTargetArchivePath(Target, NativeCulture);
	const FString CultureArchivePath = GetTargetArchivePath(Target, Culture);
	if (IFileManager::Get().FileSize(*ManifestPath) <= 0
		|| IFileManager::Get().FileSize(*NativeArchivePath) <= 0
		|| IFileManager::Get().FileSize(*CultureArchivePath) <= 0)
	{
		SetStatus(FString::Printf(TEXT("Cannot edit '%s': run Gather + Export PO, then Import + Compile first."), *Culture));
		return FReply::Handled();
	}

	ITranslationEditor::OpenTranslationEditor(ManifestPath, NativeArchivePath, CultureArchivePath);
	SetStatus(FString::Printf(TEXT("Opened Translation Editor for %s culture '%s'."), *Target->Settings.Name, *Culture));
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::PreviewCulture(FString Culture)
{
	ULocalizationTarget* Target = GetSelectedGameTarget();
	if (!Target)
	{
		SetStatus(TEXT("Select a valid Game Target before previewing a culture."));
		return FReply::Handled();
	}
	const FString LocResPath = GetTargetArtifactPath(Target, Culture, TEXT("locres"));
	if (IFileManager::Get().FileSize(*LocResPath) <= 0)
	{
		SetStatus(FString::Printf(TEXT("Cannot preview '%s': compile its %s LocRes first."), *Culture, *Target->Settings.Name));
		return FReply::Handled();
	}

	FTextLocalizationManager::Get().ConfigureGameLocalizationPreviewLanguage(Culture);
	FTextLocalizationManager::Get().EnableGameLocalizationPreview(Culture);

	FString Detail = FString::Printf(TEXT("Game localization preview: %s (Editor language unchanged)"), *Culture);
	if (IsNKMTargetSelected() && !Document.Tables.IsEmpty() && !Document.Tables[0].Entries.IsEmpty())
	{
		const FNKMLocalizationTable& Table = Document.Tables[0];
		const FNKMLocalizationEntry& Entry = Table.Entries[0];
		FName RuntimeTableId;
		if (FNKMTextRef::ResolveTableId(FName(*Table.Id), RuntimeTableId))
		{
			const FText Preview = FText::FromStringTable(RuntimeTableId, Entry.Key, EStringTableLoadingPolicy::FindOrFullyLoad);
			Detail += FString::Printf(TEXT("\n%s::%s = %s"), *Table.Id, *Entry.Key, *Preview.ToString());
		}
	}
	SetStatus(Detail);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::RestoreCulture()
{
	FTextLocalizationManager::Get().ConfigureGameLocalizationPreviewLanguage(PreviousPreviewLanguage);
	if (PreviousPreviewLanguage.IsEmpty())
	{
		FTextLocalizationManager::Get().DisableGameLocalizationPreview();
	}
	else
	{
		FTextLocalizationManager::Get().EnableGameLocalizationPreview(PreviousPreviewLanguage);
	}
	SetStatus(PreviousPreviewLanguage.IsEmpty()
		? TEXT("Game localization preview disabled. Editor language was not changed.")
		: FString::Printf(TEXT("Game localization preview restored: %s"), *PreviousPreviewLanguage));
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::SelectTab(const int32 TabIndex)
{
	ActiveTabIndex = TabIndex;
	TabSwitcher->SetActiveWidgetIndex(TabIndex);
	if (TabIndex == 0) RefreshDashboard();
	if (TabIndex == 1) RefreshSourceFiles();
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::RefreshDashboard()
{
	const FString PreferredTargetName = SelectedGameTarget.IsValid() ? SelectedGameTarget->Name : FString();
	ReloadDashboardState(PreferredTargetName, false);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::RefreshSourceExplorer()
{
	RefreshSourceFiles();
	RefreshTextIndex();
	SetStatus(FString::Printf(TEXT("Found %d registered localization source file(s)."), SourceFiles.Num()));
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::BrowseSourceRoot()
{
	IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
	if (!Desktop || !SourceRootTextBox.IsValid()) return FReply::Handled();
	const FString CurrentRoot = FPaths::ConvertRelativePathToFull(
		FPaths::ProjectDir() / GetDefault<UNKMLocalizationSettings>()->GetNormalizedAuthoringSourceRoot());
	const FString DefaultPath = FPaths::DirectoryExists(CurrentRoot) ? CurrentRoot : FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir());
	FString SelectedFolder;
	const void* ParentWindow = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr);
	if (Desktop->OpenDirectoryDialog(ParentWindow, TEXT("Select NKM localization source folder"), DefaultPath, SelectedFolder))
	{
		SourceRootTextBox->SetText(FText::FromString(SelectedFolder));
		ApplySourceRoot();
	}
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::ApplySourceRoot()
{
	if (bPipelineRunning || FNKMLocalizationOneClickPipelineTask::IsRunning()) { SetStatus(TEXT("Wait for the localization pipeline before changing settings.")); return FReply::Handled(); }
	if (!SourceRootTextBox.IsValid()) return FReply::Handled();
	UNKMLocalizationSettings* Settings = GetMutableDefault<UNKMLocalizationSettings>();
	FString NewRoot;
	if (!UNKMLocalizationSettings::TryNormalizeProjectRelativeDirectory(SourceRootTextBox->GetText().ToString(), NewRoot))
	{
		SourceRootTextBox->SetText(FText::FromString(Settings->GetNormalizedAuthoringSourceRoot()));
		SetStatus(TEXT("Source folder must be a non-empty folder inside the project directory."));
		return FReply::Handled();
	}

	const FString PreviousRoot = Settings->AuthoringSourceRoot.Path;
	Settings->AuthoringSourceRoot.Path = NewRoot;
	if (!Settings->TryUpdateDefaultConfigFile())
	{
		Settings->AuthoringSourceRoot.Path = PreviousRoot;
		SourceRootTextBox->SetText(FText::FromString(Settings->GetNormalizedAuthoringSourceRoot()));
		SetStatus(TEXT("Unable to save Authoring Source Root to DefaultGame.ini. Check that the file is writable."));
		return FReply::Handled();
	}

	SourceRootTextBox->SetText(FText::FromString(NewRoot));
	RefreshSourceFiles();
	SetStatus(FString::Printf(
		TEXT("Source folder set to %s%s. Found %d registered localization source file(s)."),
		*NewRoot,
		FPaths::DirectoryExists(FPaths::ProjectDir() / NewRoot) ? TEXT("") : TEXT(" (folder does not exist yet)"),
		SourceFiles.Num()));
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::ResetSourceRoot()
{
	if (SourceRootTextBox.IsValid())
	{
		SourceRootTextBox->SetText(FText::FromString(UNKMLocalizationSettings::GetDefaultAuthoringSourceRoot()));
	}
	return ApplySourceRoot();
}

FReply SNKMLocalizationDashboard::PreviousSetupStep()
{
	SetupStep = FMath::Max(0, SetupStep - 1);
	if (SetupSwitcher.IsValid()) SetupSwitcher->SetActiveWidgetIndex(SetupStep);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::NextSetupStep()
{
	SetupStep = FMath::Min(2, SetupStep + 1);
	if (SetupSwitcher.IsValid()) SetupSwitcher->SetActiveWidgetIndex(SetupStep);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::ApplySetupWizard()
{
	if (bPipelineRunning || FNKMLocalizationOneClickPipelineTask::IsRunning()) { SetStatus(TEXT("Wait for the localization pipeline before changing settings.")); return FReply::Handled(); }
	FNKMLocalizationResult Result;
	if (!SetupTargetNameTextBox.IsValid()
		|| !SetupTablePrefixTextBox.IsValid()
		|| !SetupNativeCultureTextBox.IsValid()
		|| !SetupCulturesTextBox.IsValid()
		|| !SetupStringTableRootTextBox.IsValid())
	{
		Result.AddError(TEXT("NKMLOC_SETUP_UI"), TEXT("Setup controls are unavailable. Reopen the NKM Localization window."));
		SetResultStatus(TEXT("Apply Setup"), Result, false);
		return FReply::Handled();
	}

	const FString TargetName = SetupTargetNameTextBox->GetText().ToString().TrimStartAndEnd();
	const FString TablePrefix = SetupTablePrefixTextBox->GetText().ToString().TrimStartAndEnd();
	const FString NativeCulture = SetupNativeCultureTextBox->GetText().ToString().TrimStartAndEnd();
	const FString StringTableRoot = SetupStringTableRootTextBox->GetText().ToString().TrimStartAndEnd();
	TArray<FString> Cultures;
	SetupCulturesTextBox->GetText().ToString().ParseIntoArray(Cultures, TEXT(","), true);
	for (FString& Culture : Cultures) Culture.TrimStartAndEndInline();
	Cultures.RemoveAll([](const FString& Culture) { return Culture.IsEmpty(); });
	Cultures.Remove(NativeCulture);
	Cultures.Insert(NativeCulture, 0);

	if (TargetName.IsEmpty() || NativeCulture.IsEmpty() || StringTableRoot.IsEmpty())
	{
		Result.AddError(TEXT("NKMLOC_SETUP_REQUIRED"), TEXT("Target name, native language, and String Table folder are required."));
		SetResultStatus(TEXT("Apply Setup"), Result, false);
		return FReply::Handled();
	}

	UNKMLocalizationSettings* Settings = GetMutableDefault<UNKMLocalizationSettings>();
	const FString PreviousTargetName = Settings->LocalizationTargetName;
	const FString PreviousTablePrefix = Settings->TableIdPrefix;
	const FString PreviousNativeCulture = Settings->NativeCulture;
	const TArray<FString> PreviousCultures = Settings->SupportedCultures;
	const FDirectoryPath PreviousStringTableRoot = Settings->StringTableAssetRoot;

	Settings->LocalizationTargetName = TargetName;
	Settings->TableIdPrefix = TablePrefix;
	Settings->NativeCulture = NativeCulture;
	Settings->SupportedCultures = Cultures;
	Settings->StringTableAssetRoot.Path = StringTableRoot;
	const bool bSucceeded = FNKMLocalizationPathConfigurator::Apply(Result);
	if (!bSucceeded)
	{
		Settings->LocalizationTargetName = PreviousTargetName;
		Settings->TableIdPrefix = PreviousTablePrefix;
		Settings->NativeCulture = PreviousNativeCulture;
		Settings->SupportedCultures = PreviousCultures;
		Settings->StringTableAssetRoot = PreviousStringTableRoot;
	}
	else
	{
		ReloadDashboardState(Settings->LocalizationTargetName, true, &Result);
		if (PreviousTargetName != Settings->LocalizationTargetName)
		{
			Result.AddWarning(
				TEXT("NKMLOC_RESTART_RUNTIME_PATH"),
				TEXT("The Localization Target name changed. Target and dashboard state were reloaded, but Unreal reads runtime LocalizationPaths at startup; restart the editor before previewing the renamed target."));
		}
	}
	SetResultStatus(TEXT("Apply Setup"), Result, bSucceeded && !Result.HasErrors());
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::BrowseSource()
{
	if (!ConfirmDiscardChanges()) return FReply::Handled();
	IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
	if (!Desktop) return FReply::Handled();
	TArray<FString> Files;
	const void* ParentWindow = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr);
	if (Desktop->OpenFileDialog(ParentWindow, TEXT("Select NKM localization source"), FPaths::ProjectDir(), TEXT(""), TEXT("Localization source (*.json;*.csv)|*.json;*.csv"), EFileDialogFlags::None, Files) && !Files.IsEmpty())
	{
		SourcePathTextBox->SetText(FText::FromString(Files[0]));
		LoadCurrentSource(true);
	}
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::LoadSource()
{
	if (ConfirmDiscardChanges()) LoadCurrentSource(true);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::ValidateSource()
{
	ApplyRowsToDocument();
	FNKMLocalizationResult Result;
	const bool bValid = FNKMLocalizationValidator::Validate(Document, Result);
	SetResultStatus(TEXT("Validate"), Result, bValid);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::PreviewDiff()
{
	ApplyRowsToDocument();
	FNKMLocalizationResult Result;
	TArray<FNKMStringTableDiff> Diffs;
	const bool bSucceeded = FNKMStringTableSynchronizer::Preview(Document, Diffs, Result);
	FString Detail = bSucceeded ? TEXT("Preview Diff: Succeeded") : TEXT("Preview Diff: Failed");
	for (const FNKMStringTableDiff& Diff : Diffs)
	{
		Detail += FString::Printf(
			TEXT("\n%s: +%d ~%d -%d%s"),
			*Diff.TableId,
			Diff.Added,
			Diff.Updated,
			Diff.Removed,
			Diff.bNamespaceChanged ? TEXT(" namespace-change") : TEXT(""));
	}
	const FString Diagnostics = DiagnosticsToString(Result);
	if (!Diagnostics.IsEmpty()) Detail += TEXT("\n") + Diagnostics;
	SetStatus(Detail);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::ApplyPathSettings()
{
	if (bPipelineRunning || FNKMLocalizationOneClickPipelineTask::IsRunning()) { SetStatus(TEXT("Wait for the localization pipeline before changing settings.")); return FReply::Handled(); }
	FNKMLocalizationResult Result;
	const bool bSucceeded = FNKMLocalizationPathConfigurator::Apply(Result);
	SetResultStatus(TEXT("Apply Path Settings"), Result, bSucceeded);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::MigrateBindingTexts()
{
	FNKMLocalizationResult Result;
	const bool bSucceeded = FNKMTextBindingMigrator::MigrateConfiguredProfiles(false, Result);
	SetResultStatus(TEXT("Migrate Bound Texts"), Result, bSucceeded);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::BrowseRecordCsv()
{
	IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
	if (!Desktop) return FReply::Handled();
	TArray<FString> Files;
	const void* ParentWindow = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr);
	if (Desktop->OpenFileDialog(ParentWindow, TEXT("Select gameplay record CSV"), FPaths::ProjectDir(), TEXT(""), TEXT("CSV files (*.csv)|*.csv"), EFileDialogFlags::None, Files)
		&& !Files.IsEmpty())
	{
		RecordCsvPathTextBox->SetText(FText::FromString(Files[0]));
	}
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::ReconcileBoundRecords()
{
	ApplyRowsToDocument();
	FNKMLocalizationResult Result;
	if (Document.Target.IsEmpty() || Document.NativeCulture.IsEmpty() || Document.Tables.IsEmpty())
	{
		Result.AddError(TEXT("NKMLOC_BINDING_SOURCE_NOT_LOADED"), TEXT("Load the binding profile's authoritative JSON before reconciling records."));
		SetResultStatus(TEXT("Reconcile Bound Records"), Result, false);
		return FReply::Handled();
	}
	const FName ProfileName(*BindingProfileTextBox->GetText().ToString().TrimStartAndEnd());
	const FNKMTextBindingProfile* Profile = GetDefault<UNKMLocalizationSettings>()->FindTextBindingProfile(ProfileName);
	if (!Profile)
	{
		Result.AddError(TEXT("NKMLOC_BINDING_PROFILE"), FString::Printf(TEXT("Unknown binding profile '%s'."), *ProfileName.ToString()));
		SetResultStatus(TEXT("Reconcile Bound Records"), Result, false);
		return FReply::Handled();
	}

	TUniquePtr<INKMLocalizationRecordProvider> Provider = FNKMLocalizationRecordProviderFactory::Create(
		*Profile,
		RecordCsvPathTextBox->GetText().ToString(),
		Result);
	FNKMTextBindingReconcileReport Report;
	const bool bSucceeded = Provider
		&& FNKMTextBindingReconciler::Reconcile(*Profile, *Provider, Document, Report, Result);
	if (bSucceeded)
	{
		RebuildSourceRows();
		bIsDirty = bIsDirty || !Report.AddedKeys.IsEmpty() || !Report.UpdatedMetadataKeys.IsEmpty();
		Result.AddWarning(
			TEXT("NKMLOC_BINDING_SUMMARY"),
			FString::Printf(TEXT("records=%d added=%d metadata=%d orphans=%d"), Report.RecordCount, Report.AddedKeys.Num(), Report.UpdatedMetadataKeys.Num(), Report.OrphanKeys.Num()),
			Profile->TableId.ToString());
	}
	SetResultStatus(TEXT("Reconcile Bound Records"), Result, bSucceeded);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::ValidateBindingCoverage()
{
	ApplyRowsToDocument();
	FNKMLocalizationResult Result;
	const FName ProfileName(*BindingProfileTextBox->GetText().ToString().TrimStartAndEnd());
	const FNKMTextBindingProfile* Profile = GetDefault<UNKMLocalizationSettings>()->FindTextBindingProfile(ProfileName);
	if (!Profile)
	{
		Result.AddError(TEXT("NKMLOC_BINDING_PROFILE"), FString::Printf(TEXT("Unknown binding profile '%s'."), *ProfileName.ToString()));
		SetResultStatus(TEXT("Binding Coverage"), Result, false);
		return FReply::Handled();
	}

	TUniquePtr<INKMLocalizationRecordProvider> Provider = FNKMLocalizationRecordProviderFactory::Create(
		*Profile,
		RecordCsvPathTextBox->GetText().ToString(),
		Result);
	FNKMTextBindingCoverageReport Report;
	const bool bSucceeded = Provider
		&& FNKMTextBindingCoverageValidator::Validate(*Profile, *Provider, Document, Report, Result);
	SetResultStatus(TEXT("Binding Coverage"), Result, bSucceeded);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::SaveSource() { SaveCurrentSource(); return FReply::Handled(); }

FReply SNKMLocalizationDashboard::SyncSource()
{
	if (bPipelineRunning || FNKMLocalizationOneClickPipelineTask::IsRunning()) { SetStatus(TEXT("A localization pipeline operation is already running.")); return FReply::Handled(); }
	FNKMLocalizationResult Result;
	if (!FNKMLocalizationPathConfigurator::Apply(Result))
	{
		SetResultStatus(TEXT("Apply Path Settings"), Result, false);
		return FReply::Handled();
	}
	TArray<FNKMStringTableDiff> Diffs;
	ApplyRowsToDocument();
	FNKMLocalizationDocument Merged;
	if (!FNKMLocalizationTextIndexBuilder::MergeRegisteredSource(GetSourcePath(), Document, Merged, Result)
		|| !FNKMStringTableSynchronizer::Preview(Merged, Diffs, Result))
	{
		SetResultStatus(TEXT("Preview before Sync"), Result, false);
		return FReply::Handled();
	}

	int32 RemovedCount = 0;
	for (const FNKMStringTableDiff& Diff : Diffs) RemovedCount += Diff.Removed;
	if (RemovedCount > 0
		&& FMessageDialog::Open(
			EAppMsgType::YesNo,
			FText::Format(LOCTEXT("ConfirmRemovedKeys", "This sync removes {0} String Table key(s). Continue?"), RemovedCount)) != EAppReturnType::Yes)
	{
		SetStatus(TEXT("Sync cancelled before saving or changing assets."));
		return FReply::Handled();
	}
	if (bPipelineRunning)
	{
		SetStatus(TEXT("A localization pipeline operation is already running."));
		return FReply::Handled();
	}
	TGuardValue<bool> RunningGuard(bPipelineRunning, true);
	FScopedSlowTask SlowTask(3.0f, LOCTEXT("SyncPipelineProgress", "Saving source, syncing String Tables, and gathering localization..."));
	SlowTask.MakeDialog(false);

	SlowTask.EnterProgressFrame(1.0f, LOCTEXT("SaveSourceProgress", "Saving canonical source..."));
	FNKMLocalizationPublishTransaction Publication;
	FString Error;
	if (!Publication.CaptureFile(GetSourcePath(), Error) || !Publication.CaptureFile(GetSourcePath() + TEXT(".bak"), Error)
		|| !FNKMLocalizationPipelineRunner::CaptureArtifacts(Publication, Result, true))
	{ SetStatus(Error + DiagnosticsToString(Result)); return FReply::Handled(); }
	if (!SaveCurrentSource()) return FReply::Handled();
	if (!Publication.RecordFileWrite(GetSourcePath(), Error) || !Publication.RecordFileWrite(GetSourcePath() + TEXT(".bak"), Error))
	{ SetStatus(Error); return FReply::Handled(); }
	Diffs.Reset();
	SlowTask.EnterProgressFrame(1.0f, LOCTEXT("SyncAssetProgress", "Synchronizing String Table Assets..."));
	bool bSucceeded = FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(Result)
		&& FNKMStringTableSynchronizer::Sync(Merged, Diffs, Result, &Publication);
	if (bSucceeded)
	{
		SlowTask.EnterProgressFrame(1.0f, LOCTEXT("GatherProgress", "Gathering and exporting PO files..."));
		FNKMLocalizationPipelineReport Report;
		bSucceeded = FNKMLocalizationPipelineRunner::Run(TEXT("GatherExport"), false, Result, Report, &Publication);
	}
	if (bSucceeded && !Publication.Commit(&Error)) { bSucceeded = false; Result.AddError(TEXT("NKMLOC-JOURNAL-COMMIT"), Error); }
	if (!bSucceeded)
	{
		bIsDirty = true;
		if (!Publication.Rollback(Error)) { Result.AddError(TEXT("NKMLOC-SYNC-ROLLBACK"), Error); }
	}
	SetResultStatus(TEXT("Save + Sync + Gather/Export"), Result, bSucceeded);
	RefreshTranslationRows();
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::AddEntry()
{
	if (Document.Tables.IsEmpty())
	{
		SetStatus(TEXT("Load a valid source document before adding entries."));
		return FReply::Handled();
	}
	const FName TableId = GetExplicitDefaultTableId();
	if (TableId.IsNone())
	{
		SetStatus(TEXT("Choose a valid CSV/Simple JSON Table before adding an entry to a multi-table document."));
		return FReply::Handled();
	}
	SourceRows.Add(MakeShared<FNKMSourceEditorRow>(FNKMSourceEditorRow{TableId.ToString(), TEXT("New.Entry"), TEXT("새 텍스트"), {}}));
	bIsDirty = true;
	SourceList->RequestListRefresh();
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::RemoveSelectedEntries()
{
	if (!SourceList->GetSelectedItems().IsEmpty()) bIsDirty = true;
	for (const TSharedPtr<FNKMSourceEditorRow>& Selected : SourceList->GetSelectedItems()) SourceRows.Remove(Selected);
	SourceList->ClearSelection();
	SourceList->RequestListRefresh();
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::AuditGameplayCsv()
{
	if (Document.Tables.IsEmpty())
	{
		SetStatus(TEXT("Load the localization source before auditing gameplay CSV."));
		return FReply::Handled();
	}
	IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
	if (!Desktop) return FReply::Handled();
	TArray<FString> Files;
	const void* ParentWindow = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr);
	if (!Desktop->OpenFileDialog(ParentWindow, TEXT("Select gameplay CSV"), FPaths::ProjectDir(), TEXT(""), TEXT("CSV (*.csv)|*.csv"), EFileDialogFlags::None, Files) || Files.IsEmpty()) return FReply::Handled();

	ApplyRowsToDocument();
	FNKMLocalizationResult Result;
	FNKMGameplayTextCsvAuditReport Audit;
	const FName DefaultTableId = GetExplicitDefaultTableId();
	if (Document.Tables.Num() > 1 && DefaultTableId.IsNone())
	{
		SetStatus(TEXT("Gameplay CSV audit requires an explicit default table for key-only references in a multi-table document."));
		return FReply::Handled();
	}
	const bool bSucceeded = FNKMGameplayTextCsvAuditor::AuditFile(Files[0], Document, DefaultTableId, {}, Audit, Result);
	FString Detail = FString::Printf(TEXT("Audit %s; checked %d reference(s); %d issue(s)."), bSucceeded ? TEXT("succeeded") : TEXT("failed"), Audit.CheckedReferenceCount, Audit.Issues.Num());
	for (const FNKMGameplayTextCsvIssue& Issue : Audit.Issues)
	{
		Detail += FString::Printf(TEXT("\n%s row %d, %s='%s': %s"), *Issue.Code, Issue.Row, *Issue.Column, *Issue.Value, *Issue.Message);
	}
	if (!DiagnosticsToString(Result).IsEmpty()) Detail += TEXT("\n") + DiagnosticsToString(Result);
	SetStatus(Detail);
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::RunPipeline(FString Mode)
{
	if (bPipelineRunning || FNKMLocalizationOneClickPipelineTask::IsRunning())
	{
		SetStatus(TEXT("A localization pipeline operation is already running."));
		return FReply::Handled();
	}
	TGuardValue<bool> RunningGuard(bPipelineRunning, true);
	FScopedSlowTask SlowTask(1.0f, FText::Format(LOCTEXT("PipelineProgress", "Running NKM localization: {0}"), FText::FromString(Mode)));
	SlowTask.MakeDialog(false);
	SlowTask.EnterProgressFrame(1.0f);
	FNKMLocalizationResult Result;
	FNKMLocalizationPipelineReport Report;
	const bool bNeedsCoverage = Mode.Equals(TEXT("GatherExport"), ESearchCase::IgnoreCase)
		|| Mode.Equals(TEXT("Verify"), ESearchCase::IgnoreCase);
	const bool bSucceeded = FNKMLocalizationPathConfigurator::Apply(Result)
		&& (!bNeedsCoverage || FNKMTextBindingCoverageValidator::ValidateConfiguredProfiles(Result))
		&& FNKMLocalizationPipelineRunner::Run(Mode, false, Result, Report);
	SetResultStatus(Mode, Result, bSucceeded);
	RefreshTranslationRows();
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::RunOneClickPipeline()
{
	if (bPipelineRunning || FNKMLocalizationOneClickPipelineTask::IsRunning())
	{
		SetStatus(TEXT("A localization pipeline operation is already running."));
		return FReply::Handled();
	}
	if (!IsNKMTargetSelected())
	{
		SetStatus(TEXT("Build All is available only for the NKM Localization Game Target."));
		return FReply::Handled();
	}
	if (bIsDirty && !SaveCurrentSource())
	{
		return FReply::Handled();
	}

	bPipelineRunning = true;
	bOneClickStageAnnounced = false;
	bHasPipelineProgress = true;
	PipelineProgressFraction = 0.0f;
	PipelineProgressMessage = TEXT("0% - Preparing Build All Localization...");
	OneClickPipelineTask = MakeUnique<FNKMLocalizationOneClickPipelineTask>(false);
	SetStatus(PipelineProgressMessage);
	RegisterActiveTimer(
		0.0f,
		FWidgetActiveTimerDelegate::CreateSP(this, &SNKMLocalizationDashboard::AdvanceOneClickPipeline));
	return FReply::Handled();
}

FReply SNKMLocalizationDashboard::CancelOneClickPipeline()
{
	if (OneClickPipelineTask)
	{
		OneClickPipelineTask->RequestCancel();
		SetStatus(TEXT("Cancellation requested; the current localization stage will finish first."));
	}
	return FReply::Handled();
}

EActiveTimerReturnType SNKMLocalizationDashboard::AdvanceOneClickPipeline(
	double InCurrentTime,
	float InDeltaTime)
{
	if (!OneClickPipelineTask)
	{
		bPipelineRunning = false;
		return EActiveTimerReturnType::Stop;
	}

	// Stage execution polls a child process; Slate continues updating throughout GatherText.
	if (!bOneClickStageAnnounced)
	{
		UpdateOneClickProgress();
		bOneClickStageAnnounced = true;
		return EActiveTimerReturnType::Continue;
	}

	OneClickPipelineTask->Advance();
	PipelineProgressFraction = OneClickPipelineTask->GetProgressFraction();
	bOneClickStageAnnounced = false;
	if (OneClickPipelineTask->IsFinished())
	{
		FinishOneClickPipeline();
		return EActiveTimerReturnType::Stop;
	}
	return EActiveTimerReturnType::Continue;
}

void SNKMLocalizationDashboard::UpdateOneClickProgress()
{
	if (!OneClickPipelineTask)
	{
		return;
	}

	const int32 CompletedSteps = OneClickPipelineTask->GetCompletedStepCount();
	const int32 TotalSteps = FNKMLocalizationOneClickPipelineTask::GetTotalStepCount();
	PipelineProgressFraction = OneClickPipelineTask->GetProgressFraction();
	PipelineProgressMessage = FString::Printf(
		TEXT("%d%% - Step %d of %d: %s..."),
		FMath::RoundToInt(PipelineProgressFraction * 100.0f),
		CompletedSteps + 1,
		TotalSteps,
		*OneClickPipelineTask->GetCurrentStageName());
	SetStatus(PipelineProgressMessage);
}

void SNKMLocalizationDashboard::FinishOneClickPipeline()
{
	if (!OneClickPipelineTask)
	{
		return;
	}

	const bool bSucceeded = OneClickPipelineTask->WasSuccessful();
	const FNKMLocalizationPipelineReport Report = OneClickPipelineTask->GetReport();
	FNKMLocalizationResult Result = OneClickPipelineTask->GetResult();
	const FString LastStage = OneClickPipelineTask->GetCurrentStageName();
	PipelineProgressFraction = OneClickPipelineTask->GetProgressFraction();
	PipelineProgressMessage = bSucceeded
		? TEXT("100% - Build All Localization completed.")
		: FString::Printf(
			TEXT("%d%% - Failed while %s."),
			FMath::RoundToInt(PipelineProgressFraction * 100.0f),
			*LastStage);
	OneClickPipelineTask.Reset();
	bPipelineRunning = false;
	bOneClickStageAnnounced = false;
	ReloadDashboardState(GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName, true, &Result);
	SetResultStatus(
		FString::Printf(
			TEXT("One-Click Build All (%d sources, %d texts, %d tables)"),
			Report.SourceFileCount,
			Report.IndexedTextCount,
			Report.StringTableCount),
		Result,
		bSucceeded && !Result.HasErrors());
}

bool SNKMLocalizationDashboard::LoadCurrentSource(const bool bRequireValid)
{
	SelectedSourcePath = GetSourcePath();
	if (SelectedSourcePath.IsEmpty())
	{
		SetStatus(TEXT("Choose a source JSON or CSV file."));
		return false;
	}
	FNKMLocalizationSourceContext Context;
	Context.NativeCulture = GetDefault<UNKMLocalizationSettings>()->NativeCulture;
	Context.TableId = DefaultTableIdTextBox->GetText().ToString();
	Context.AssetPath = DefaultAssetPathTextBox->GetText().ToString();
	FNKMLocalizationResult Result;
	bool bSucceeded = FNKMLocalizationSourceReader::LoadFile(SelectedSourcePath, Context, Document, Result);
	if (bSucceeded && bRequireValid) bSucceeded = FNKMLocalizationValidator::Validate(Document, Result);
	if (bSucceeded) RebuildSourceRows();
	if (bSucceeded)
	{
		bIsDirty = false;
		LoadedSourceTimestamp = IFileManager::Get().GetTimeStamp(*SelectedSourcePath);
	}
	SetResultStatus(TEXT("Load"), Result, bSucceeded);
	return bSucceeded;
}

bool SNKMLocalizationDashboard::SaveCurrentSource()
{
	if (FNKMLocalizationOneClickPipelineTask::IsRunning()) { SetStatus(TEXT("Wait for Build All Localization before saving source texts.")); return false; }
	FNKMLocalizationTargetLock TargetLock;
	FString LockError;
	if (!TargetLock.Acquire(LockError)) { SetStatus(LockError); return false; }
	SelectedSourcePath = GetSourcePath();
	if (!FPaths::GetExtension(SelectedSourcePath).Equals(TEXT("json"), ESearchCase::IgnoreCase))
	{
		SetStatus(TEXT("Grid saving is supported for structured JSON only. CSV remains an import format."));
		return false;
	}
	ApplyRowsToDocument();
	FNKMLocalizationResult Result;
	const bool bValid = FNKMLocalizationValidator::Validate(Document, Result);
	const bool bExisted = IFileManager::Get().FileExists(*SelectedSourcePath);
	const FDateTime CurrentTimestamp = bExisted
		? IFileManager::Get().GetTimeStamp(*SelectedSourcePath)
		: FDateTime();
	if (bValid && bExisted && LoadedSourceTimestamp != FDateTime() && CurrentTimestamp != LoadedSourceTimestamp
		&& FMessageDialog::Open(
			EAppMsgType::YesNo,
			LOCTEXT("OverwriteExternalLocalizationChange", "This localization source changed on disk after it was loaded. Overwrite the external change?"))
			!= EAppReturnType::Yes)
	{
		SetStatus(TEXT("Save cancelled because the localization source changed externally."));
		return false;
	}
	FString PrepareError;
	bool bSaved = bValid && PrepareLocalizationFileForWrite(SelectedSourcePath, PrepareError);
	if (!bSaved && !PrepareError.IsEmpty())
	{
		Result.AddError(TEXT("NKMLOC-SOURCE-CHECKOUT"), PrepareError);
	}
	if (bSaved && bExisted)
	{
		const FString BackupPath = SelectedSourcePath + TEXT(".bak");
		bSaved = IFileManager::Get().Copy(*BackupPath, *SelectedSourcePath, true, true) == COPY_OK;
		if (!bSaved)
		{
			Result.AddError(TEXT("NKMLOC-SOURCE-BACKUP"), FString::Printf(TEXT("Failed to create backup '%s'."), *BackupPath));
		}
	}
	if (bSaved)
	{
		bSaved = FNKMLocalizationSourceWriter::SaveStructuredJson(SelectedSourcePath, Document, Result);
	}
	if (bSaved)
	{
		bIsDirty = false;
		LoadedSourceTimestamp = IFileManager::Get().GetTimeStamp(*SelectedSourcePath);
		if (!bExisted)
		{
			ISourceControlProvider& Provider = ISourceControlModule::Get().GetProvider();
			if (Provider.IsEnabled())
			{
				Provider.Execute(ISourceControlOperation::Create<FMarkForAdd>(), SelectedSourcePath);
			}
		}
	}
	SetResultStatus(TEXT("Save"), Result, bSaved);
	return bSaved;
}

void SNKMLocalizationDashboard::RebuildSourceRows()
{
	SourceRows.Reset();
	for (const FNKMLocalizationTable& Table : Document.Tables)
	{
		for (const FNKMLocalizationEntry& Entry : Table.Entries)
		{
			SourceRows.Add(MakeShared<FNKMSourceEditorRow>(FNKMSourceEditorRow{Table.Id, Entry.Key, Entry.SourceString, Entry.MetaData}));
		}
	}
	SourceRows.Sort([](const TSharedPtr<FNKMSourceEditorRow>& Left, const TSharedPtr<FNKMSourceEditorRow>& Right)
	{
		return Left->TableId == Right->TableId ? Left->Key < Right->Key : Left->TableId < Right->TableId;
	});
	SourceList->RequestListRefresh();
}

void SNKMLocalizationDashboard::ApplyRowsToDocument()
{
	for (FNKMLocalizationTable& Table : Document.Tables) Table.Entries.Reset();
	for (const TSharedPtr<FNKMSourceEditorRow>& Row : SourceRows)
	{
		if (FNKMLocalizationTable* Table = Document.Tables.FindByPredicate([&Row](const FNKMLocalizationTable& Candidate) { return Candidate.Id == Row->TableId; }))
		{
			Table->Entries.Add({Row->Key, Row->SourceString, Row->MetaData});
		}
	}
}

void SNKMLocalizationDashboard::RefreshSourceFiles()
{
	const FString SourceRoot = FPaths::ConvertRelativePathToFull(
		FPaths::ProjectDir() / GetDefault<UNKMLocalizationSettings>()->GetNormalizedAuthoringSourceRoot());
	TArray<FString> DiscoveredFiles;
	FNKMLocalizationTextIndexBuilder::DiscoverSourceFiles(SourceRoot, DiscoveredFiles);

	SourceFiles.Reset();
	for (const FString& AbsolutePath : DiscoveredFiles)
	{
		FString RelativePath = AbsolutePath;
		FString RelativeRoot = SourceRoot;
		FPaths::NormalizeDirectoryName(RelativeRoot);
		RelativeRoot += TEXT("/");
		FPaths::MakePathRelativeTo(RelativePath, *RelativeRoot);
		SourceFiles.Add(MakeShared<FNKMSourceFileRow>(FNKMSourceFileRow{AbsolutePath, RelativePath}));
	}
	if (SourceFileList.IsValid())
	{
		SourceFileList->RequestListRefresh();
	}
}

void SNKMLocalizationDashboard::OnSourceFileSelected(
	TSharedPtr<FNKMSourceFileRow> Item,
	ESelectInfo::Type SelectInfo)
{
	if (!Item.IsValid() || FPaths::IsSamePath(Item->AbsolutePath, GetSourcePath()))
	{
		return;
	}
	if (!ConfirmDiscardChanges())
	{
		if (SourceFileList.IsValid()) SourceFileList->ClearSelection();
		return;
	}

	SourcePathTextBox->SetText(FText::FromString(Item->AbsolutePath));
	LoadCurrentSource(true);
}

void SNKMLocalizationDashboard::RefreshGameTargets(const FString& PreferredTargetName)
{
	const FString PreviousName = SelectedGameTarget.IsValid() ? SelectedGameTarget->Name : FString();
	const FString ConfiguredTargetName = GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName;
	GameTargets.Reset();
	if (const ULocalizationTargetSet* TargetSet = ULocalizationSettings::GetGameTargetSet())
	{
		for (ULocalizationTarget* Target : TargetSet->TargetObjects)
		{
			if (Target && !Target->Settings.Name.IsEmpty())
			{
				FNKMLocalizationTargetManager::RefreshTargetStatus(*Target);
				GameTargets.Add(MakeShared<FNKMGameTargetRow>(FNKMGameTargetRow{Target->Settings.Name, Target}));
			}
		}
	}
	GameTargets.Sort([](const TSharedPtr<FNKMGameTargetRow>& Left, const TSharedPtr<FNKMGameTargetRow>& Right)
	{
		return Left->Name < Right->Name;
	});

	SelectedGameTarget = nullptr;
	const FString DesiredName = !PreferredTargetName.IsEmpty()
		? PreferredTargetName
		: PreviousName.IsEmpty() ? ConfiguredTargetName : PreviousName;
	for (const TSharedPtr<FNKMGameTargetRow>& Item : GameTargets)
	{
		if (Item->Name == DesiredName)
		{
			SelectedGameTarget = Item;
			break;
		}
	}
	if (!SelectedGameTarget.IsValid() && !GameTargets.IsEmpty())
	{
		SelectedGameTarget = GameTargets[0];
	}
	if (GameTargetComboBox.IsValid())
	{
		GameTargetComboBox->RefreshOptions();
		GameTargetComboBox->SetSelectedItem(SelectedGameTarget);
	}
}

void SNKMLocalizationDashboard::ReloadDashboardState(
	FString PreferredTargetName,
	const bool bSynchronizeNKMTarget,
	FNKMLocalizationResult* OutResult)
{
	GetMutableDefault<UNKMLocalizationSettings>()->ReloadConfig();
	LoadSetupFields();

	FNKMLocalizationResult LocalResult;
	FNKMLocalizationResult& Result = OutResult ? *OutResult : LocalResult;
	const bool bTargetSynchronized = !bSynchronizeNKMTarget || FNKMLocalizationTargetManager::EnsureTarget(Result);

	// Rebuild the rows and reacquire the selected target from the current target set.
	// Keeping the old row would keep its weak target pointer and display state alive.
	RefreshGameTargets(PreferredTargetName);
	RefreshTextIndex();
	RefreshTranslationRows();
	if (!ArtifactRefreshWarning.IsEmpty())
	{
		Result.AddWarning(TEXT("NKMLOC_ARTIFACT_REQUERY"), ArtifactRefreshWarning);
	}
	if (!OutResult)
	{
		if (!bTargetSynchronized)
		{
			SetResultStatus(TEXT("Reload Localization Target"), Result, false);
		}
		else if (!ArtifactRefreshWarning.IsEmpty())
		{
			SetStatus(ArtifactRefreshWarning);
		}
	}
}

void SNKMLocalizationDashboard::OnGameTargetSelected(
	TSharedPtr<FNKMGameTargetRow> Item,
	ESelectInfo::Type SelectInfo)
{
	if (!Item.IsValid() || Item == SelectedGameTarget)
	{
		return;
	}
	SelectedGameTarget = Item;
	RefreshDashboard();
	SetStatus(IsNKMTargetSelected()
		? FString::Printf(TEXT("Selected NKM Game Target '%s'. Build All is available."), *Item->Name)
		: FString::Printf(TEXT("Selected Unreal Game Target '%s' in read-only inspection mode."), *Item->Name));
}

ULocalizationTarget* SNKMLocalizationDashboard::GetSelectedGameTarget() const
{
	return SelectedGameTarget.IsValid() ? SelectedGameTarget->Target.Get() : nullptr;
}

bool SNKMLocalizationDashboard::IsNKMTargetSelected() const
{
	ULocalizationTarget* Target = GetSelectedGameTarget();
	return Target && Target->Settings.Name == GetDefault<UNKMLocalizationSettings>()->LocalizationTargetName;
}

void SNKMLocalizationDashboard::RefreshTextIndex()
{
	IndexRows.Reset();
	DataTableRows.Reset();
	if (DataTableList.IsValid()) { DataTableList->RequestListRefresh(); }
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	ULocalizationTarget* SelectedTarget = GetSelectedGameTarget();
	if (!SelectedTarget)
	{
		if (OverviewSummaryText.IsValid())
		{
			OverviewSummaryText->SetText(LOCTEXT("NoGameTarget", "No Unreal Game Target is configured."));
		}
		if (IndexList.IsValid()) IndexList->RequestListRefresh();
		return;
	}

	if (!IsNKMTargetSelected())
	{
		FString NativeCulture;
		if (SelectedTarget->Settings.SupportedCulturesStatistics.IsValidIndex(SelectedTarget->Settings.NativeCultureIndex))
		{
			NativeCulture = SelectedTarget->Settings.SupportedCulturesStatistics[SelectedTarget->Settings.NativeCultureIndex].CultureName;
		}
		const FString NativePOPath = NativeCulture.IsEmpty()
			? FString()
			: LocalizationConfigurationScript::GetDefaultPOPath(SelectedTarget, NativeCulture);
		FString PortableObjectText;
		if (!NativePOPath.IsEmpty() && FFileHelper::LoadFileToString(PortableObjectText, *NativePOPath))
		{
			FPortableObjectFormatDOM PortableObject;
			FText ParseError;
			if (PortableObject.FromString(PortableObjectText, &ParseError))
			{
				TSet<FString> Identities;
				for (auto Iterator = PortableObject.GetEntriesIterator(); Iterator; ++Iterator)
				{
					const TSharedPtr<FPortableObjectEntry>& POEntry = Iterator.Value();
					if (!POEntry.IsValid() || POEntry->MsgId.IsEmpty()) continue;
					FString Namespace;
					FString Key;
					FString Source;
					FString Translation;
					PortableObjectPipeline::ParseBasicPOFileEntry(
						*POEntry,
						Namespace,
						Key,
						Source,
						Translation,
						ELocalizedTextCollapseMode::IdenticalTextIdAndSource,
						EPortableObjectFormat::Unreal);
					const FString Identity = Namespace + TEXT("::") + Key;
					if (Namespace.IsEmpty() || Key.IsEmpty() || Identities.Contains(Identity)) continue;
					Identities.Add(Identity);
					IndexRows.Add(MakeShared<FNKMTextIndexRow>(FNKMTextIndexRow{
						Namespace,
						Key,
						Source,
						TEXT("Unreal"),
						FPaths::GetCleanFilename(NativePOPath)}));
				}
			}
		}
		if (OverviewSummaryText.IsValid())
		{
			OverviewSummaryText->SetText(FText::FromString(FString::Printf(
				TEXT("Target: %s    Native: %s    Languages: %d\nTexts: %d    Mode: Unreal Localization Dashboard (read-only)\nData: %s"),
				*SelectedTarget->Settings.Name,
				NativeCulture.IsEmpty() ? TEXT("Not configured") : *NativeCulture,
				SelectedTarget->Settings.SupportedCulturesStatistics.Num(),
				IndexRows.Num(),
				*LocalizationConfigurationScript::GetDataDirectory(SelectedTarget))));
		}
		if (IndexList.IsValid()) IndexList->RequestListRefresh();
		return;
	}

	FNKMLocalizationTextIndex Index;
	FNKMLocalizationResult Result;
	const bool bIndexed = FNKMLocalizationTextIndexBuilder::Build(Index, Result);
	if (bIndexed)
	{
		DataTableRows.Reset();
		int32 NKMSourceCount = 0;
		int32 UnrealGatheredCount = 0;
		TSet<FString> Tables;
		for (const FNKMLocalizationIndexedText& Entry : Index.Entries)
		{
			const bool bNKMSource = Entry.Origin == ENKMLocalizationTextOrigin::NKMSource;
			NKMSourceCount += bNKMSource ? 1 : 0;
			UnrealGatheredCount += bNKMSource ? 0 : 1;
			if (Entry.Origin != ENKMLocalizationTextOrigin::DataTable && !Entry.AssetPath.IsEmpty()) { Tables.Add(Entry.AssetPath); }
			FString Location = Entry.SourcePath.IsEmpty() ? TEXT("Gathered") : Entry.SourcePath;
			if (Entry.Origin == ENKMLocalizationTextOrigin::DataTable)
			{
				for (const auto& Translation : Entry.Translations)
				{ Location += FString::Printf(TEXT("\n%s: %s"), *Translation.Culture, *FNKMLocalizationTextIndexBuilder::LexToString(Translation.State)); }
			}
			IndexRows.Add(MakeShared<FNKMTextIndexRow>(FNKMTextIndexRow{
				Entry.Namespace,
				Entry.Key,
				Entry.SourceString,
				bNKMSource ? TEXT("NKM JSON") : Entry.Origin == ENKMLocalizationTextOrigin::ManualStringTable ? TEXT("String Table") : Entry.Origin == ENKMLocalizationTextOrigin::DataTable ? TEXT("DataTable") : TEXT("Unreal"),
				Location, Entry.AssetPath}));
			if (Entry.Origin == ENKMLocalizationTextOrigin::DataTable) { DataTableRows.Add(IndexRows.Last()); }
		}
		if (DataTableList.IsValid()) { DataTableList->RequestListRefresh(); }
		if (OverviewSummaryText.IsValid())
		{
			OverviewSummaryText->SetText(FText::FromString(FString::Printf(
				TEXT("Target: %s    Native: %s    Languages: %d\nSources: %d    String Tables: %d    Texts: %d (NKM %d + Unreal %d)\nIndex: %s"),
				*Index.Target,
				*Index.NativeCulture,
				Settings->SupportedCultures.Num(),
				Index.Documents.Num(),
				Tables.Num(),
				Index.Entries.Num(),
				NKMSourceCount,
				UnrealGatheredCount,
				*FNKMLocalizationTextIndexBuilder::GetDefaultOutputPath())));
		}
	}
	else if (OverviewSummaryText.IsValid())
	{
		FString Detail = FString::Printf(
			TEXT("Target: %s    Native: %s    Languages: %d\nThe text index needs attention before Build All can run."),
			*Settings->LocalizationTargetName,
			*Settings->NativeCulture,
			Settings->SupportedCultures.Num());
		const FString Diagnostics = DiagnosticsToString(Result);
		if (!Diagnostics.IsEmpty()) Detail += TEXT("\n") + Diagnostics;
		OverviewSummaryText->SetText(FText::FromString(Detail));
	}
	if (IndexList.IsValid()) IndexList->RequestListRefresh();
}

void SNKMLocalizationDashboard::LoadSetupFields()
{
	const UNKMLocalizationSettings* Settings = GetDefault<UNKMLocalizationSettings>();
	if (SetupTargetNameTextBox.IsValid()) SetupTargetNameTextBox->SetText(FText::FromString(Settings->LocalizationTargetName));
	if (SetupTablePrefixTextBox.IsValid()) SetupTablePrefixTextBox->SetText(FText::FromString(Settings->TableIdPrefix));
	if (SetupNativeCultureTextBox.IsValid()) SetupNativeCultureTextBox->SetText(FText::FromString(Settings->NativeCulture));
	if (SetupCulturesTextBox.IsValid()) SetupCulturesTextBox->SetText(FText::FromString(FString::Join(Settings->SupportedCultures, TEXT(", "))));
	if (SetupStringTableRootTextBox.IsValid()) SetupStringTableRootTextBox->SetText(FText::FromString(Settings->GetNormalizedStringTableAssetRoot()));
}

void SNKMLocalizationDashboard::RefreshTranslationRows()
{
	TranslationRows.Reset();
	ArtifactRefreshWarning.Reset();
	ULocalizationTarget* Target = GetSelectedGameTarget();
	if (!Target)
	{
		if (TranslationList.IsValid()) TranslationList->RequestListRefresh();
		return;
	}
	for (const FCultureStatistics& CultureStatistics : Target->Settings.SupportedCulturesStatistics)
	{
		const FString& Culture = CultureStatistics.CultureName;
		const FString POPath = GetTargetArtifactPath(Target, Culture, TEXT("po"));
		const FString LocResPath = GetTargetArtifactPath(Target, Culture, TEXT("locres"));
		const FArtifactProbe POProbe = ProbeArtifact(POPath);
		const FArtifactProbe LocResProbe = ProbeArtifact(LocResPath);
		const int64 POSize = POProbe.Size;
		const int64 LocResSize = LocResProbe.Size;
		FNKMTranslationStatus TranslationStatus;
		FString AnalyzeError;
		const bool bAnalyzed = POSize > 0 && FNKMTranslationStatusAnalyzer::AnalyzeFile(POPath, TranslationStatus, AnalyzeError);
		const FString ProgressStatus = !POProbe.bExists
			? TEXT("No PO")
			: POSize <= 0
				? TEXT("Empty PO")
			: bAnalyzed
				? FString::Printf(
					TEXT("%d / %d (%.1f%%)"),
					TranslationStatus.Translated,
					TranslationStatus.Total,
					TranslationStatus.Total > 0 ? (100.0 * TranslationStatus.Translated / TranslationStatus.Total) : 0.0)
				: TEXT("Invalid PO");
		const FString POStatus = !POProbe.bExists
			? TEXT("Missing")
			: POSize <= 0
				? TEXT("Empty")
			: bAnalyzed
				? FString::Printf(
					TEXT("Stale:%d Missing:%d Invalid:%d"),
					TranslationStatus.Stale,
					TranslationStatus.Missing,
					TranslationStatus.Invalid)
				: FString::Printf(TEXT("Invalid PO: %s"), *AnalyzeError);
		FString ArtifactToolTip = FString::Printf(TEXT("PO: %s\nLocRes: %s"), *POPath, *LocResPath);
		if (POProbe.bRecoveredByDirectRead || LocResProbe.bRecoveredByDirectRead)
		{
			ArtifactToolTip += TEXT("\nThe initial file-manager lookup was stale; the artifact was found by an automatic direct disk recheck.");
			ArtifactRefreshWarning = FString::Printf(
				TEXT("The %s artifact lookup was stale. NKM Localization automatically rechecked the disk and refreshed the row. Hover the row to inspect the paths."),
				*Culture);
		}
		TranslationRows.Add(MakeShared<FNKMTranslationStatusRow>(FNKMTranslationStatusRow{
			Culture,
			ProgressStatus,
			POStatus,
			LocResSize > 0
				? FString::Printf(TEXT("Compiled (%lld bytes)"), LocResSize)
				: LocResProbe.bExists ? TEXT("Empty") : TEXT("Missing"),
			ArtifactToolTip,
			TranslationStatus.Total,
			TranslationStatus.Translated,
			TranslationStatus.Stale,
			TranslationStatus.Missing,
			TranslationStatus.Invalid}));
	}
	if (TranslationList.IsValid()) TranslationList->RequestListRefresh();
}

void SNKMLocalizationDashboard::SetResultStatus(
	const FString& Operation,
	const FNKMLocalizationResult& Result,
	const bool bSucceeded)
{
	FString Status = FString::Printf(TEXT("%s: %s"), *Operation, bSucceeded ? TEXT("Succeeded") : TEXT("Failed"));
	const FString Diagnostics = DiagnosticsToString(Result);
	if (!Diagnostics.IsEmpty()) Status += TEXT("\n") + Diagnostics;
	SetStatus(Status);
}

void SNKMLocalizationDashboard::SetStatus(const FString& Status)
{
	if (StatusText.IsValid()) StatusText->SetText(FText::FromString(Status));
}

FString SNKMLocalizationDashboard::GetSourcePath() const
{
	FString Path = SourcePathTextBox.IsValid() ? SourcePathTextBox->GetText().ToString().TrimStartAndEnd() : FString();
	return Path.IsEmpty() || !FPaths::IsRelative(Path) ? Path : FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Path);
}

FName SNKMLocalizationDashboard::GetExplicitDefaultTableId() const
{
	const FString Requested = DefaultTableIdTextBox.IsValid()
		? DefaultTableIdTextBox->GetText().ToString().TrimStartAndEnd()
		: FString();
	if (!Requested.IsEmpty()
		&& Document.Tables.ContainsByPredicate([&Requested](const FNKMLocalizationTable& Table) { return Table.Id == Requested; }))
	{
		return FName(*Requested);
	}
	return Document.Tables.Num() == 1 ? FName(*Document.Tables[0].Id) : NAME_None;
}

bool SNKMLocalizationDashboard::ConfirmDiscardChanges() const
{
	return !bIsDirty
		|| FMessageDialog::Open(
			EAppMsgType::YesNo,
			LOCTEXT("DiscardUnsavedSource", "Discard unsaved localization source changes?")) == EAppReturnType::Yes;
}

#undef LOCTEXT_NAMESPACE
