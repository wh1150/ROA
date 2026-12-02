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
#include "System/TerTimeValueDetails.h"
#include "TargetInfo/TerTargetInfoDetails.h"
#include "ScreenEffect/TerWorldScanDetails.h"
#include "VFX/TerHitVFXEntryDetails.h"
#include "VFX/TerFluidTrailAuthor.h"
#include "VFX/TerFluidTrailPath.h"
#include "World/TerRestCatalogDetails.h"
#include "World/TerDecalComponentVisualizer.h"
#include "World/TerDecalComponentDetails.h"
#include "World/TerCutoutComponentVisualizer.h"
#include "Map/TerCutoutComponent.h"
#include "Map/TerDecalComponent.h"
#include "Editor/UnrealEdEngine.h"
#include "UnrealEdGlobals.h"
#include "Misc/CoreDelegates.h"
#include "MapImport/TerBlueprintLevelPasteTool.h"
#include "Rendering/TerMeshBlendEditorMenu.h"
#include "MessageLogModule.h"
#include "Engine/Selection.h"
#include "EngineUtils.h"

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
		Properties.RegisterCustomClassLayout(TEXT("TerRestCatalog"),
			FOnGetDetailCustomizationInstance::CreateStatic(&FTerRestCatalogDetails::MakeInstance));
		Properties.RegisterCustomClassLayout(TEXT("TerDecalComponent"),
			FOnGetDetailCustomizationInstance::CreateStatic(&FTerDecalComponentDetails::MakeInstance));
		FModuleManager::LoadModuleChecked<FMessageLogModule>(TEXT("MessageLog"))
			.RegisterLogListing(TEXT("TerRestCatalog"), NSLOCTEXT("TerRestCatalog", "LogLabel", "Rest Catalog"));
		Properties.RegisterCustomPropertyTypeLayout(TEXT("TerTimeValue"),
			FOnGetPropertyTypeCustomizationInstance::CreateStatic(&FTerTimeValueDetails::MakeInstance));
		Properties.RegisterCustomPropertyTypeLayout(TEXT("TerTargetCornerScanSettings"),
			FOnGetPropertyTypeCustomizationInstance::CreateStatic(&FTerTargetInfoDetails::MakeInstance));
		Properties.RegisterCustomPropertyTypeLayout(TEXT("TerTargetInfoPresentation"),
			FOnGetPropertyTypeCustomizationInstance::CreateStatic(&FTerTargetInfoDetails::MakeInstance));
		Properties.RegisterCustomPropertyTypeLayout(TEXT("TerDodgeWorldScanSettings"),
			FOnGetPropertyTypeCustomizationInstance::CreateStatic(&FTerWorldScanSettingsDetails::MakeInstance));
		Properties.RegisterCustomPropertyTypeLayout(TEXT("TerHitVFXEntry"),
			FOnGetPropertyTypeCustomizationInstance::CreateStatic(&FTerHitVFXEntryDetails::MakeInstance));
		FEditorDelegates::BeginPIE.AddRaw(this, &FTerEditorModule::OnBeginPIE);
		// 얼굴 편집 도구는 에디터에서만 등록한다. 런타임 모듈에는 UI 의존성을 추가하지 않는다.
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(FName("TerSugetFaceEditor"),
			FOnSpawnTab::CreateStatic(&SpawnTerSugetFaceEditor))
			.SetDisplayName(FText::FromString(TEXT("Suget Face Editor")));
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(
			this, &FTerEditorModule::RegisterFaceMenu));
		if (GUnrealEd)
		{
			RegisterVisualizers();
		}
		else
		{
			FCoreDelegates::GetOnPostEngineInit().AddRaw(this, &FTerEditorModule::RegisterVisualizers);
		}
	}

	virtual void ShutdownModule() override
	{
		FCoreDelegates::GetOnPostEngineInit().RemoveAll(this);
		if (GUnrealEd)
		{
			GUnrealEd->UnregisterComponentVisualizer(UTerDecalComponent::StaticClass()->GetFName());
			GUnrealEd->UnregisterComponentVisualizer(UTerCutoutComponent::StaticClass()->GetFName());
		}
		UnregisterSugetFaceSequencer();
		if (FMessageLogModule* MessageLog = FModuleManager::GetModulePtr<FMessageLogModule>(TEXT("MessageLog")))
		{
			MessageLog->UnregisterLogListing(TEXT("TerRestCatalog"));
		}
		if (FPropertyEditorModule* Properties =
			FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
		{
			Properties->UnregisterCustomClassLayout(TEXT("TerRestCatalog"));
			Properties->UnregisterCustomClassLayout(TEXT("TerDecalComponent"));
			Properties->UnregisterCustomPropertyTypeLayout(TEXT("TerTimeValue"));
			Properties->UnregisterCustomPropertyTypeLayout(TEXT("TerHitVFXEntry"));
			Properties->UnregisterCustomPropertyTypeLayout(TEXT("TerDodgeWorldScanSettings"));
			Properties->UnregisterCustomPropertyTypeLayout(TEXT("TerTargetCornerScanSettings"));
			Properties->UnregisterCustomPropertyTypeLayout(TEXT("TerTargetInfoPresentation"));
		}
		FEditorDelegates::BeginPIE.RemoveAll(this);
		FTerMeshBlendEditorMenu::UnregisterMenus();
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(FName("TerSugetFaceEditor"));
	}

private:
	void RegisterVisualizers()
	{
		if (!GUnrealEd)
		{
			return;
		}
		const TSharedPtr<FComponentVisualizer> DecalVisualizer = MakeShared<FTerDecalComponentVisualizer>();
		GUnrealEd->RegisterComponentVisualizer(UTerDecalComponent::StaticClass()->GetFName(), DecalVisualizer);
		DecalVisualizer->OnRegister();
		const TSharedPtr<FComponentVisualizer> CutoutVisualizer = MakeShared<FTerCutoutComponentVisualizer>();
		GUnrealEd->RegisterComponentVisualizer(UTerCutoutComponent::StaticClass()->GetFName(), CutoutVisualizer);
		CutoutVisualizer->OnRegister();
	}

	void OpenFluidTrailAuthor()
	{
		if (!GEditor || GEditor->PlayWorld) { return; }
		UWorld* World = GEditor->GetEditorWorldContext().World();
		if (!World) { return; }
		ATerFluidTrailAuthor* Author = nullptr;
		for (TActorIterator<ATerFluidTrailAuthor> It(World); It; ++It) { Author = *It; break; }
		if (!Author) { Author = World->SpawnActor<ATerFluidTrailAuthor>(); }
		if (!Author) { return; }
		if (auto* Path = GEditor->GetSelectedObjects()->GetTop<UTerFluidTrailPath>()) { Author->Path = Path; }
		Author->LoadPath();
		GEditor->SelectNone(false, true);
		GEditor->SelectActor(Author, true, true);
		GEditor->MoveViewportCamerasToActor(*Author, false);
	}

	void RegisterFaceMenu()
	{
		FToolMenuOwnerScoped Owner(this);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
		Menu->FindOrAddSection("Ter").AddMenuEntry("TerSugetFaceEditor",
			FText::FromString(TEXT("Suget Face Editor")),
			FText::FromString(TEXT("수겟봇 포즈와 얼굴 애니메이션을 편집합니다.")), FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&OpenSugetFaceEditor)));
		Menu->FindOrAddSection("Ter").AddMenuEntry("TerFluidTrailAuthor",
			FText::FromString(TEXT("Fluid Trail Author")),
			FText::FromString(TEXT("주먹 궤도를 추출하고 안개 반응 범위와 복구를 미리 봅니다.")), FSlateIcon(),
			FUIAction(FExecuteAction::CreateRaw(this, &FTerEditorModule::OpenFluidTrailAuthor)));
		FTerBlueprintLevelPasteTool::RegisterMenus();
		FTerMeshBlendEditorMenu::RegisterMenus();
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
