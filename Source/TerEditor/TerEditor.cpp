// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"

#include "Editor.h"
#include "Engine/Engine.h"
#include "GameModes/TerExperienceManager.h"
#include "SugetFace/STerSugetFaceEditor.h"
#include "SugetFace/TerSugetFaceSequencer.h"
#include "Framework/Docking/TabManager.h"
#include "ToolMenus.h"
#include "HAL/IConsoleManager.h"
#include "PropertyEditorModule.h"
#include "TargetInfo/TerTargetInfoDetails.h"

static void OpenSugetFaceEditor()
{
	FGlobalTabmanager::Get()->TryInvokeTab(FName("TerSugetFaceEditor"));
}

static void OpenSugetFaceEditorAssets(const TArray<FString>& Paths)
{
	ConfigureTerSugetFaceEditor(FGlobalTabmanager::Get()->TryInvokeTab(
		FName("TerSugetFaceEditor")), Paths);
}

static FAutoConsoleCommand SugetFaceEditorCommand(TEXT("Ter.SugetFaceEditor"),
	TEXT("Open the Suget face pose and animation editor."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&OpenSugetFaceEditorAssets));

class FTerEditorModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		RegisterSugetFaceSequencer();
		FPropertyEditorModule& Properties =
			FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
		Properties.RegisterCustomPropertyTypeLayout(TEXT("TerTargetCornerScanSettings"),
			FOnGetPropertyTypeCustomizationInstance::CreateStatic(&FTerTargetInfoDetails::MakeInstance));
		Properties.RegisterCustomPropertyTypeLayout(TEXT("TerTargetInfoPresentation"),
			FOnGetPropertyTypeCustomizationInstance::CreateStatic(&FTerTargetInfoDetails::MakeInstance));
		FEditorDelegates::BeginPIE.AddRaw(this, &FTerEditorModule::OnBeginPIE);
		// 얼굴 편집 도구는 에디터에서만 등록한다. 런타임 모듈에는 UI 의존성을 추가하지 않는다.
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(FName("TerSugetFaceEditor"),
			FOnSpawnTab::CreateStatic(&SpawnTerSugetFaceEditor))
			.SetDisplayName(FText::FromString(TEXT("Suget Face Editor")));
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(
			this, &FTerEditorModule::RegisterFaceMenu));
	}

	virtual void ShutdownModule() override
	{
		UnregisterSugetFaceSequencer();
		if (FPropertyEditorModule* Properties =
			FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
		{
			Properties->UnregisterCustomPropertyTypeLayout(TEXT("TerTargetCornerScanSettings"));
			Properties->UnregisterCustomPropertyTypeLayout(TEXT("TerTargetInfoPresentation"));
		}
		FEditorDelegates::BeginPIE.RemoveAll(this);
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(FName("TerSugetFaceEditor"));
	}

private:
	void RegisterFaceMenu()
	{
		FToolMenuOwnerScoped Owner(this);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
		Menu->FindOrAddSection("Ter").AddMenuEntry("TerSugetFaceEditor",
			FText::FromString(TEXT("Suget Face Editor")),
			FText::FromString(TEXT("수겟봇 포즈와 얼굴 애니메이션을 편집합니다.")), FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&OpenSugetFaceEditor)));
	}

	void OnBeginPIE(const bool bIsSimulating)
	{
		if (GEngine)
		{
			if (UTerExperienceManager* ExperienceManager = GEngine->GetEngineSubsystem<UTerExperienceManager>())
			{
				ExperienceManager->OnPlayInEditorBegun();
			}
		}
	}
};

IMPLEMENT_MODULE(FTerEditorModule, TerEditor);
