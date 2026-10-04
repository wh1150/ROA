// Copyright Epic Games, Inc. All Rights Reserved.

#include "GoogleSheetLoader.h"

#include "GoogleSheetConfig.h"
#include "Config/GoogleSheetConfigCustomization.h"
#include "Dashboard/SGoogleSheetDashboard.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Styling/AppStyle.h"
#include "Editor.h"
#include "EditorReimportHandler.h"
#include "Subsystems/ImportSubsystem.h"
#include "Parser/SheetDataTableUtils.h"
#include "Engine/DataTable.h"

#define LOCTEXT_NAMESPACE "FGoogleSheetLoaderModule"

static const FName GoogleSheetDashboardTabName("GoogleSheetDashboard");

void FGoogleSheetLoaderModule::StartupModule()
{
	if (GEditor)
	{
		auto* Imports = GEditor->GetEditorSubsystem<UImportSubsystem>();
		PreImportHandle = Imports->OnAssetPreImport.AddLambda([this](UFactory*, UClass* Class, UObject* Parent, const FName& Name, const TCHAR*)
		{ if (Class && Class->IsChildOf(UDataTable::StaticClass())) { CaptureDataTable(FindObject<UDataTable>(Parent, *Name.ToString())); } });
		PostImportHandle = Imports->OnAssetPostImport.AddLambda([this](UFactory*, UObject* Object) { CompleteDataTableImport(Object); });
	}
	PreReimportHandle = FReimportManager::Instance()->OnPreReimport().AddRaw(this, &FGoogleSheetLoaderModule::CaptureDataTable);
	PostReimportHandle = FReimportManager::Instance()->OnPostReimport().AddLambda([this](UObject* Object, bool bSuccess)
	{ if (bSuccess) { CompleteDataTableImport(Object); } else { ImportSnapshots.Remove(Object); } });
	FPropertyEditorModule& PropertyModule =
	FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");

	// 1. 기존 디테일 커스터마이징 등록
	PropertyModule.RegisterCustomClassLayout(
		UGoogleSheetConfig::StaticClass()->GetFName(),
		FOnGetDetailCustomizationInstance::CreateStatic(
			&FGoogleSheetConfigCustomization::MakeInstance)
	);

	PropertyModule.NotifyCustomizationModuleChanged();

	if (GIsEditor && !IsRunningCommandlet())
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
			GoogleSheetDashboardTabName,
			FOnSpawnTab::CreateRaw(
				this,
				&FGoogleSheetLoaderModule::OnSpawnDashboardTab))
			.SetDisplayName(LOCTEXT("FGoogleSheetDashboardTabTitle", "Google Sheet Dashboard"))
			.SetMenuType(ETabSpawnerMenuType::Enabled)
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FGoogleSheetLoaderModule::RegisterMenus));
	}
}

void FGoogleSheetLoaderModule::ShutdownModule()
{
	if (GEditor)
	{
		auto* Imports = GEditor->GetEditorSubsystem<UImportSubsystem>();
		Imports->OnAssetPreImport.Remove(PreImportHandle);
		Imports->OnAssetPostImport.Remove(PostImportHandle);
	}
	FReimportManager::Instance()->OnPreReimport().Remove(PreReimportHandle);
	FReimportManager::Instance()->OnPostReimport().Remove(PostReimportHandle);
	ImportSnapshots.Reset();
	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(GoogleSheetDashboardTabName);

	if (UToolMenus::Get())
	{
		UToolMenus::UnregisterOwner(this);
	}

	if (FModuleManager::Get().IsModuleLoaded("PropertyEditor"))
	{
		FPropertyEditorModule& PropertyModule =
			FModuleManager::GetModuleChecked<FPropertyEditorModule>("PropertyEditor");
		PropertyModule.UnregisterCustomClassLayout(
			UGoogleSheetConfig::StaticClass()->GetFName());
	}
}

void FGoogleSheetLoaderModule::CaptureDataTable(UObject* Object)
{
	if (UDataTable* Table = Cast<UDataTable>(Object); Table && !ImportSnapshots.Contains(Object))
	{ ImportSnapshots.Emplace(Object, TStrongObjectPtr<UDataTable>(DuplicateObject<UDataTable>(Table, GetTransientPackage()))); }
}

void FGoogleSheetLoaderModule::CompleteDataTableImport(UObject* Object)
{
	if (UDataTable* Table = Cast<UDataTable>(Object))
	{
		if (auto* Snapshot = ImportSnapshots.Find(Object))
		{ SheetDataTableUtils::PreserveNativeImportTextKeys(Table, Snapshot->Get()); ImportSnapshots.Remove(Object); }
	}
	else if (!Object) { ImportSnapshots.Reset(); }
}

TSharedRef<SDockTab> FGoogleSheetLoaderModule::OnSpawnDashboardTab(
	const FSpawnTabArgs& SpawnTabArgs)
{
	return SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		[
			SNew(SGoogleSheetDashboard)
		];
}

void FGoogleSheetLoaderModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);

	// 툴바의 'Play' 섹션 옆에 버튼 추가
	UToolMenu* ToolbarMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar");
	if (ToolbarMenu)
	{
		FToolMenuSection& Section = ToolbarMenu->FindOrAddSection("GoogleSheet");
		
		FToolMenuEntry Entry = FToolMenuEntry::InitToolBarButton(
			"OpenGoogleSheetDashboard",
			FUIAction(FExecuteAction::CreateRaw(this, &FGoogleSheetLoaderModule::OnOpenDashboard)),
			LOCTEXT("DashboardLabel", "Sheet Loader"),
			LOCTEXT("DashboardTooltip", "Open the Google Sheet dashboard"),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "EditorViewport.RelativeTransformMode")
		);
		
		Section.AddEntry(Entry);
	}

	UToolMenu* ToolsMenu =
		UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
	if (ToolsMenu)
	{
		FToolMenuSection& Section =
			ToolsMenu->FindOrAddSection("GoogleSheetLoader");

		Section.AddEntry(FToolMenuEntry::InitMenuEntry(
			"OpenGoogleSheetDashboardFromTools",
			LOCTEXT("DashboardMenuLabel", "Google Sheet Dashboard"),
			LOCTEXT("DashboardMenuTooltip", "Open the Google Sheet dashboard"),
			FSlateIcon(
				FAppStyle::GetAppStyleSetName(),
				"EditorViewport.RelativeTransformMode"),
			FUIAction(FExecuteAction::CreateRaw(
				this,
				&FGoogleSheetLoaderModule::OnOpenDashboard))));
	}
}

void FGoogleSheetLoaderModule::OnOpenDashboard()
{
	FGlobalTabmanager::Get()->TryInvokeTab(GoogleSheetDashboardTabName);
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FGoogleSheetLoaderModule, GoogleSheetLoader)
