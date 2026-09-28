#include "Modules/ModuleManager.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "SNKMDialogueGraphEditor.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "FNKMDialogueEditorModule"

namespace
{
	const FName DialogueEditorTabName(TEXT("NKMDialogueGraphEditor"));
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

		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
			DialogueEditorTabName,
			FOnSpawnTab::CreateRaw(this, &FNKMDialogueEditorModule::SpawnDialogueEditorTab))
			.SetDisplayName(LOCTEXT("DialogueEditorTitle", "NKM Dialogue Editor"))
			.SetTooltipText(LOCTEXT("DialogueEditorTooltip", "Edit schema v4 Dialogue JSON as a visual graph."));

		ToolMenusHandle = UToolMenus::RegisterStartupCallback(
			FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FNKMDialogueEditorModule::RegisterMenus));
	}

	virtual void ShutdownModule() override
	{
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
};

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FNKMDialogueEditorModule, NKMDialogueEditor);
