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
#include "EditorBuildUtils.h"

// 비활성: UE 5.8의 FStaticLightingSystem::FinishLightmassProcess는 결과 적용 전에 레벨 BuiltData 전체를 무효화한다.
// 라이팅 시나리오가 없는 단일 레벨에서는 선택하지 않은 메시의 라이트맵이 모두 지워지므로 실행을 막는다.
static constexpr bool bTerSelectedLightingBuildEnabled = false;

static bool CanBuildSelectedLighting()
{
	return bTerSelectedLightingBuildEnabled && GEditor && !GEditor->PlayWorld && !GEditor->IsLightingBuildCurrentlyRunning()
		&& GEditor->GetSelectedActorCount() > 0;
}

// 엔진 Build 메뉴는 OnlyBuildSelected를 매번 끄므로, 선택 빌드 옵션을 잠시 기록하고 빌드를 시작한 뒤 원래 값으로 되돌린다.
static void BuildSelectedLighting(ELightingBuildQuality Quality)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World || !CanBuildSelectedLighting())
	{
		UE_LOG(LogTemp, Warning, TEXT("선택 라이팅 빌드는 비활성화되어 있습니다: 단일 레벨에서 선택하지 않은 라이트맵이 모두 지워집니다."));
		return;
	}
	int32 PrevQuality = Quality_Preview;
	GConfig->GetInt(TEXT("LightingBuildOptions"), TEXT("QualityLevel"), PrevQuality, GEditorPerProjectIni);
	GConfig->SetBool(TEXT("LightingBuildOptions"), TEXT("OnlyBuildSelected"), true, GEditorPerProjectIni);
	GConfig->SetInt(TEXT("LightingBuildOptions"), TEXT("QualityLevel"), Quality, GEditorPerProjectIni);
	FEditorBuildUtils::EditorBuild(World, FBuildOptions::BuildLighting, false);
	GConfig->SetBool(TEXT("LightingBuildOptions"), TEXT("OnlyBuildSelected"), false, GEditorPerProjectIni);
	GConfig->SetInt(TEXT("LightingBuildOptions"), TEXT("QualityLevel"), PrevQuality, GEditorPerProjectIni);
}

static FAutoConsoleCommand GTerBuildSelectedLightingCmd(
	TEXT("Ter.BuildSelectedLighting"),
	TEXT("선택한 액터만 라이팅 빌드. 인자: 0=Preview 1=Medium 2=High 3=Production"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		const int32 Quality = Args.Num() > 0 ? FMath::Clamp(FCString::Atoi(*Args[0]), 0, 3) : 0;
		BuildSelectedLighting(static_cast<ELightingBuildQuality>(Quality));
	}));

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
		if (UToolMenu* BuildMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Build"))
		{
			BuildMenu->FindOrAddSection("LevelEditorLighting").AddSubMenu("TerBuildSelectedLighting",
				FText::FromString(TEXT("선택한 것만 라이팅 빌드")),
				FText::FromString(TEXT("비활성: UE 5.8 단일 레벨에서는 선택하지 않은 라이트맵이 모두 지워집니다.")),
				FNewToolMenuDelegate::CreateLambda([](UToolMenu* SubMenu)
				{
					FToolMenuSection& Section = SubMenu->AddSection("Quality");
					const TPair<ELightingBuildQuality, const TCHAR*> Levels[] = {
						{ Quality_Preview, TEXT("Preview") }, { Quality_Medium, TEXT("Medium") },
						{ Quality_High, TEXT("High") }, { Quality_Production, TEXT("Production") } };
					for (const auto& Level : Levels)
					{
						Section.AddMenuEntry(FName(Level.Value), FText::FromString(Level.Value),
							FText::FromString(TEXT("선택한 액터만 이 품질로 라이팅을 빌드합니다.")), FSlateIcon(),
							FUIAction(FExecuteAction::CreateStatic(&BuildSelectedLighting, Level.Key),
								FCanExecuteAction::CreateStatic(&CanBuildSelectedLighting)));
					}
				}));
		}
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
