#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationOneClickPipeline.h"
#include "NKMLocalizationTypes.h"
#include "Widgets/SCompoundWidget.h"

class SEditableTextBox;
class STextBlock;
class ULocalizationTarget;
template<typename OptionType> class SComboBox;
template<typename ItemType> class SListView;

struct FNKMSourceFileRow
{
	FString AbsolutePath;
	FString RelativePath;
};

struct FNKMGameTargetRow
{
	FString Name;
	TWeakObjectPtr<ULocalizationTarget> Target;
};

struct FNKMSourceEditorRow
{
	FString TableId;
	FString Key;
	FString SourceString;
	TMap<FName, FString> MetaData;
};

struct FNKMTranslationStatusRow
{
	FString Culture;
	FString ProgressStatus;
	FString POStatus;
	FString LocResStatus;
	FString ArtifactToolTip;
	int32 Total = 0;
	int32 Translated = 0;
	int32 Stale = 0;
	int32 Missing = 0;
	int32 Invalid = 0;
};

struct FNKMTextIndexRow
{
	FString Namespace;
	FString Key;
	FString SourceString;
	FString Origin;
	FString SourcePath;
	FString AssetPath;
};

class SNKMLocalizationDashboard : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SNKMLocalizationDashboard) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	bool CanCloseTab() const { return !bPipelineRunning && ConfirmDiscardChanges(); }

private:
	TSharedRef<SWidget> BuildOverviewTab();
	TSharedRef<SWidget> BuildSourceTab();
	TSharedRef<SWidget> BuildSetupTab();
	TSharedRef<SWidget> BuildAdvancedTab();
	TSharedRef<ITableRow> GenerateSourceRow(TSharedPtr<FNKMSourceEditorRow> Item, const TSharedRef<STableViewBase>& OwnerTable);
	TSharedRef<ITableRow> GenerateSourceFileRow(TSharedPtr<FNKMSourceFileRow> Item, const TSharedRef<STableViewBase>& OwnerTable);
	TSharedRef<ITableRow> GenerateTranslationRow(TSharedPtr<FNKMTranslationStatusRow> Item, const TSharedRef<STableViewBase>& OwnerTable);
	TSharedRef<ITableRow> GenerateIndexRow(TSharedPtr<FNKMTextIndexRow> Item, const TSharedRef<STableViewBase>& OwnerTable);
	TSharedRef<SWidget> GenerateGameTargetOption(TSharedPtr<FNKMGameTargetRow> Item) const;

	FReply SelectTab(int32 TabIndex);
	FReply BrowseSource();
	FReply RefreshSourceExplorer();
	FReply BrowseSourceRoot();
	FReply ApplySourceRoot();
	FReply ResetSourceRoot();
	FReply LoadSource();
	FReply ValidateSource();
	FReply PreviewDiff();
	FReply ApplyPathSettings();
	FReply MigrateBindingTexts();
	FReply BrowseRecordCsv();
	FReply ReconcileBoundRecords();
	FReply ValidateBindingCoverage();
	FReply SaveSource();
	FReply SyncSource();
	FReply AddEntry();
	FReply RemoveSelectedEntries();
	FReply AuditGameplayCsv();
	FReply RefreshDashboard();
	FReply RunOneClickPipeline();
	FReply CancelOneClickPipeline();
	FReply RunPipeline(FString Mode);
	FReply PreviousSetupStep();
	FReply NextSetupStep();
	FReply ApplySetupWizard();
	FReply OpenTranslationEditor(FString Culture);
	FReply PreviewCulture(FString Culture);
	FReply RestoreCulture();

	bool LoadCurrentSource(bool bRequireValid);
	bool SaveCurrentSource();
	void RebuildSourceRows();
	void ApplyRowsToDocument();
	void RefreshSourceFiles();
	void RefreshGameTargets(const FString& PreferredTargetName = FString());
	void ReloadDashboardState(FString PreferredTargetName, bool bSynchronizeNKMTarget, FNKMLocalizationResult* OutResult = nullptr);
	void OnSourceFileSelected(TSharedPtr<FNKMSourceFileRow> Item, ESelectInfo::Type SelectInfo);
	void OnGameTargetSelected(TSharedPtr<FNKMGameTargetRow> Item, ESelectInfo::Type SelectInfo);
	void RefreshTranslationRows();
	void RefreshTextIndex();
	void LoadSetupFields();
	void SetResultStatus(const FString& Operation, const FNKMLocalizationResult& Result, bool bSucceeded);
	void SetStatus(const FString& Status);
	EActiveTimerReturnType AdvanceOneClickPipeline(double InCurrentTime, float InDeltaTime);
	void UpdateOneClickProgress();
	void FinishOneClickPipeline();
	FString GetSourcePath() const;
	FName GetExplicitDefaultTableId() const;
	ULocalizationTarget* GetSelectedGameTarget() const;
	bool IsNKMTargetSelected() const;
	bool ConfirmDiscardChanges() const;

	int32 ActiveTabIndex = 0;
	FString SelectedSourcePath;
	FDateTime LoadedSourceTimestamp;
	FString PreviousPreviewLanguage;
	bool bIsDirty = false;
	bool bPipelineRunning = false;
	bool bOneClickStageAnnounced = false;
	bool bHasPipelineProgress = false;
	float PipelineProgressFraction = 0.0f;
	FString PipelineProgressMessage;
	FString ArtifactRefreshWarning;
	int32 SetupStep = 0;
	TUniquePtr<FNKMLocalizationOneClickPipelineTask> OneClickPipelineTask;
	FNKMLocalizationDocument Document;
	TArray<TSharedPtr<FNKMSourceEditorRow>> SourceRows;
	TArray<TSharedPtr<FNKMSourceFileRow>> SourceFiles;
	TArray<TSharedPtr<FNKMGameTargetRow>> GameTargets;
	TArray<TSharedPtr<FNKMTranslationStatusRow>> TranslationRows;
	TArray<TSharedPtr<FNKMTextIndexRow>> IndexRows;

	TSharedPtr<SEditableTextBox> SourcePathTextBox;
	TSharedPtr<SEditableTextBox> SourceRootTextBox;
	TSharedPtr<SEditableTextBox> DefaultTableIdTextBox;
	TSharedPtr<SEditableTextBox> DefaultAssetPathTextBox;
	TSharedPtr<SEditableTextBox> BindingProfileTextBox;
	TSharedPtr<SEditableTextBox> RecordCsvPathTextBox;
	TSharedPtr<SEditableTextBox> SetupTargetNameTextBox;
	TSharedPtr<SEditableTextBox> SetupTablePrefixTextBox;
	TSharedPtr<SEditableTextBox> SetupNativeCultureTextBox;
	TSharedPtr<SEditableTextBox> SetupCulturesTextBox;
	TSharedPtr<SEditableTextBox> SetupStringTableRootTextBox;
	TSharedPtr<SListView<TSharedPtr<FNKMSourceEditorRow>>> SourceList;
	TSharedPtr<SListView<TSharedPtr<FNKMSourceFileRow>>> SourceFileList;
	TSharedPtr<SComboBox<TSharedPtr<FNKMGameTargetRow>>> GameTargetComboBox;
	TSharedPtr<FNKMGameTargetRow> SelectedGameTarget;
	TSharedPtr<SListView<TSharedPtr<FNKMTranslationStatusRow>>> TranslationList;
	TSharedPtr<SListView<TSharedPtr<FNKMTextIndexRow>>> IndexList;
	TSharedPtr<SListView<TSharedPtr<FNKMTextIndexRow>>> DataTableList;
	TArray<TSharedPtr<FNKMTextIndexRow>> DataTableRows;
	TSharedPtr<class SWidgetSwitcher> TabSwitcher;
	TSharedPtr<class SWidgetSwitcher> SetupSwitcher;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<STextBlock> OverviewSummaryText;
	TSharedPtr<STextBlock> SetupStepText;
};
