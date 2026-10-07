#pragma once

#include "CoreMinimal.h"
#include "TerDialogueCompiler.h"
#include "TerDialogueGraphEditorTypes.h"
#include "NKMLocalizationTextIndex.h"
#include "TerDialogueSourceBrowser.h"
#include "Widgets/SCompoundWidget.h"

class IDetailsView;
class SBox;
class SSearchBox;
class SGraphEditor;
class STerDialogueGraphPalette;
class STableViewBase;
struct FFileChangeData;
template <typename ItemType> class SListView;
template <typename ItemType> class STreeView;
class SSearchableComboBox;
template <typename OptionType> class SComboBox;
struct FEdGraphEditAction;

/** JSON-backed Dialogue graph authoring surface. */
class STerDialogueGraphEditor final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STerDialogueGraphEditor) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~STerDialogueGraphEditor() override;
	virtual void Tick(const FGeometry& AllottedGeometry, double InCurrentTime, float InDeltaTime) override;
	bool CanCloseEditor();

private:
	void RefreshSources(bool bCheckUnsavedChanges);
	void OpenSource(const TSharedPtr<FTerDialogueSourceItem>& Item, bool bCheckUnsavedChanges = true);
	bool LoadGraphFromSource(const FTerDialogueSourceItem& Item, FString& OutError);
	void RebuildGraphWidget();
	void HandleGraphChanged(const FEdGraphEditAction& Action);
	void HandleDetailsChanged(const FPropertyChangedEvent& Event);
	EActiveTimerReturnType RefreshPayloadDetails(double, float);
	void HandleGraphSelectionChanged(const TSet<UObject*>& Selection);
	void DeleteSelectedNodes();
	bool CanDeleteSelectedNodes() const;
	void CopySelectedNodes();
	void CutSelectedNodes();
	void PasteNodes();
	void DuplicateSelectedNodes();
	bool CanCopySelectedNodes() const;
	bool CanPasteNodes() const;
	bool SaveCurrentSource(FString& OutError);
	bool PrepareFileForWrite(const FString& Path, FString& OutError) const;
	bool RestoreBackup(FString& OutError);
	void FocusNodeReferencedByError(const FString& Error);
	bool BuildJson(FString& OutJson, FString& OutError) const;
	bool LoadLayout(const FString& SourcePath, FString& OutWarning);
	bool SaveLayout(FString& OutError) const;
	FString GetLayoutPath(const FString& SourcePath) const;
	bool CompileDialogueSources(bool bAllSources, FString& OutError);
	bool ConfirmSaveOrDiscard(const FText& ActionText);
	void CaptureSavedState(const FString& SourceText);
	void UpdateDirtyState();
	bool IsDirty() const { return bSemanticDirty || bLayoutDirty || bChoiceKeyMigrationPending; }
	void StartWatchingCurrentSource();
	void StopWatchingCurrentSource();
	void HandleDirectoryChanged(const TArray<FFileChangeData>& FileChanges);
	void ProcessExternalSourceChange();
	const FTerDialogueRule* GetCurrentRule() const;
	void SetStatus(const FString& Message, bool bError = false);
	FText GetStatusText() const;
	FSlateColor GetStatusColor() const;
	bool RebuildLocalizationIndex();
	void RefreshTranslationStatus(bool bNotifyGraph = true);
	FText GetSelectedCultureText() const;
	FText GetTranslationSummaryText() const;
	TSharedRef<SWidget> GenerateCultureOption(TSharedPtr<FString> Item) const;
	void HandleCultureChanged(TSharedPtr<FString> Item, ESelectInfo::Type SelectInfo);
	FReply HandleRefreshTranslationsClicked();
	FReply HandleNextTranslationIssueClicked();
	FReply HandleFindNodeClicked();
	FReply HandlePreviewPathClicked();
	FReply HandleOpenLocalizationClicked();

	FReply HandleRefreshClicked();
	FReply HandlePathSettingsClicked();
	FReply HandleNewClicked();
	FReply HandleDeleteSourceClicked();
	void DeleteSourceFromMenu(TSharedPtr<FTerDialogueSourceItem> Item);
	FReply HandleRestoreDeletedSourceClicked();
	FReply HandleReloadClicked();
	FReply HandleSaveClicked();
	FReply HandleCompileClicked();
	FReply HandleMigrateAllClicked();
	FReply HandleCleanStaleAssetsClicked();
	FReply HandleRestoreBackupClicked();
	FReply HandleUndoClicked();
	FReply HandleRedoClicked();
	TSharedRef<ITableRow> GenerateSourceRow(
		TSharedPtr<FTerDialogueSourceItem> Item,
		const TSharedRef<STableViewBase>& OwnerTable) const;
	void HandleSourceDoubleClicked(TSharedPtr<FTerDialogueSourceItem> Item);
	void RebuildSourceTree();
	void SyncSourceSelection(bool bReveal = false);
	void HandleNodeDoubleClicked(UEdGraphNode* Node);
	FReply HandleOpenSubDialogue();
	UTerDialogueEdGraphNode* GetSelectedDialogueNode() const;
	void RefreshJumpTargets();
	FText GetJumpTargetText() const;
	void HandleJumpTargetChanged(TSharedPtr<FString> Id, ESelectInfo::Type SelectInfo);

	FTerDialogueRuleSet RuleSet;
	TArray<TSharedPtr<FTerDialogueSourceItem>> Sources;
	TSharedPtr<FTerDialogueSourceItem> CurrentSource;
	TStrongObjectPtr<UTerDialogueEdGraph> Graph;
	TSharedPtr<STreeView<TSharedPtr<FTerDialogueSourceItem>>> SourceList;
	TArray<TSharedPtr<FTerDialogueSourceItem>> SourceRoots;
	TSet<FString> ExpandedSourceFolders;
	FString SourceQuery;
	TSharedPtr<SSearchBox> SourceSearchBox;
	bool bRestoringSourceTree = false;
	TSharedPtr<SSearchableComboBox> JumpTargetCombo;
	TArray<TSharedPtr<FString>> JumpTargetOptions;
	TSharedPtr<STerDialogueGraphPalette> Palette;
	TSharedPtr<SGraphEditor> GraphEditor;
	TSharedPtr<SBox> GraphHost;
	TSharedPtr<IDetailsView> DetailsView;
	TSharedPtr<FUICommandList> CommandList;
	TSharedPtr<SComboBox<TSharedPtr<FString>>> CultureComboBox;
	TSharedPtr<SSearchBox> NodeSearchBox;
	TArray<TSharedPtr<FString>> CultureOptions;
	TSharedPtr<FString> SelectedCulture;
	FNKMLocalizationTextIndex LocalizationIndex;
	TArray<TWeakObjectPtr<UTerDialogueEdGraphNode>> TranslationIssueNodes;
	FString TranslationSummary;
	FDelegateHandle GraphChangedHandle;
	int32 CurrentTranslationIssueIndex = INDEX_NONE;
	int32 LastSearchMatchIndex = INDEX_NONE;
	int32 PendingLegacyChoiceKeyMigrationCount = 0;
	FString StatusMessage;
	FString LastLayoutWarning;
	FString SavedSemanticJson;
	FString LastObservedSourceText;
	TMap<FName, FIntPoint> SavedLayoutPositions;
	FString WatchedDirectory;
	FDelegateHandle DirectoryWatcherHandle;
	double NextDirtyCheckTime = 0.0;
	double ExternalChangeDetectedAt = 0.0;
	bool bSemanticDirty = false;
	bool bLayoutDirty = false;
	bool bChoiceKeyMigrationPending = false;
	bool bExternalCheckPending = false;
	bool bExternalChangePending = false;
	bool bStatusError = false;
	bool bLocalizationIndexValid = false;
	bool bUpdatingTranslationStatus = false;
	FString DeletedSourcePath;
	FString DeletedSourceBackupPath;
};
