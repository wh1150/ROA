#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITORONLY_DATA

#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/FrontEnd/TerMainMenuWidget.h"
#include "UI/TerUIPolicy.h"
#include "UI/TerUIRootLayout.h"
#include "UI/TerUITagList.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerGameFeatureAction_ActivateTerUI.h"
#include "GameModes/TerGameFeatureAction_AddTerUIExtensions.h"
#include "GameFeaturesSubsystemSettings.h"
#include "AssetRegistry/AssetBundleData.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerAudioSettingsRoundTrip, "Ter.FrontEnd.AudioSettingsRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerAudioSettingsRoundTrip::RunTest(const FString&)
{
	auto Settings = TStrongObjectPtr<UTerGameUserSettings>(NewObject<UTerGameUserSettings>());
	Settings->MasterVolume = -1; Settings->MusicVolume = 3; Settings->EffectsVolume = 0.4f;
	Settings->DialogueVolume = std::numeric_limits<float>::quiet_NaN(); Settings->SanitizeAudioVolumes();
	TestEqual(TEXT("Negative volume clamps"), Settings->MasterVolume, 0.f);
	TestEqual(TEXT("Excess volume clamps"), Settings->MusicVolume, 1.f);
	TestEqual(TEXT("Normal volume is preserved"), Settings->EffectsVolume, 0.4f);
	TestEqual(TEXT("Non-finite volume is repaired"), Settings->DialogueVolume, 1.f);
	const FString TestFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("FrontEnd/AudioRoundTripTest.ini"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(TestFile), true);
	Settings->SaveConfig(CPF_Config, *TestFile);
	auto Reloaded = TStrongObjectPtr<UTerGameUserSettings>(NewObject<UTerGameUserSettings>());
	Reloaded->LoadConfig(UTerGameUserSettings::StaticClass(), *TestFile);
	TestEqual(TEXT("Master saved"), Reloaded->MasterVolume, 0.f); TestEqual(TEXT("Effects saved"), Reloaded->EffectsVolume, 0.4f);
	TestEqual(TEXT("Music saved"), Reloaded->MusicVolume, 1.f); TestEqual(TEXT("Dialogue saved"), Reloaded->DialogueVolume, 1.f);
	IFileManager::Get().Delete(*TestFile);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerFrontEndAssets, "Ter.FrontEnd.AssetBindingsAndDraft",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerFrontEndAssets::RunTest(const FString&)
{
	UClass* MainClass = LoadClass<UTerMainMenuWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/WBP_MainMenu.WBP_MainMenu_C"));
	UClass* SettingsClass = LoadClass<UTerSettingsWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/WBP_Options.WBP_Options_C"));
	if (!TestNotNull(TEXT("Main menu class"), MainClass) || !TestNotNull(TEXT("Options class"), SettingsClass)) { return false; }
	const auto* MainDefaults = MainClass->GetDefaultObject<UTerMainMenuWidget>();
	TestEqual(TEXT("Options class is linked"), MainDefaults->SettingsWidgetClass.Get(), SettingsClass);
	TestTrue(TEXT("UI test Start stays in current world"), MainDefaults->bStartInCurrentLevel);
	TestNull(TEXT("No external travel is linked"), MainDefaults->StartExperience.Get());
	auto Instance = TStrongObjectPtr<UGameInstance>(NewObject<UGameInstance>(GEngine)); Instance->InitializeStandalone();
	auto Settings = TStrongObjectPtr<UTerGameUserSettings>(NewObject<UTerGameUserSettings>());
	Settings->SetScreenResolution(FIntPoint(1920, 1080)); Settings->SetFullscreenMode(EWindowMode::WindowedFullscreen);
	Settings->SetOverallScalabilityLevel(2); Settings->SetFrameRateLimit(60.f); Settings->MasterVolume = 0.8f;
	{
		TGuardValue<TObjectPtr<UGameUserSettings>> Guard(GEngine->GameUserSettings, Settings.Get());
		auto Panel = TStrongObjectPtr<UTerSettingsWidget>(CreateWidget<UTerSettingsWidget>(Instance.Get(), SettingsClass));
		if (TestNotNull(TEXT("Options widget"), Panel.Get()))
		{
			Panel->TakeWidget(); Panel->ActivateWidget();
			auto* Pages = Cast<UWidgetSwitcher>(Panel->WidgetTree->FindWidget(TEXT("SettingsPages")));
			auto* Slider = Cast<USlider>(Panel->WidgetTree->FindWidget(TEXT("MasterVolume")));
			auto* Value = Cast<UTextBlock>(Panel->WidgetTree->FindWidget(TEXT("MasterValue")));
			auto* Apply = Cast<UButton>(Panel->WidgetTree->FindWidget(TEXT("ApplyButton")));
			if (TestNotNull(TEXT("Pages bound"), Pages) && TestNotNull(TEXT("Volume bound"), Slider)
				&& TestNotNull(TEXT("Value label"), Value) && TestNotNull(TEXT("Apply button"), Apply))
			{
				TestEqual(TEXT("Screen is initial page"), Pages->GetActiveWidgetIndex(), 0);
				Panel->SelectTab(TEXT("Audio")); TestEqual(TEXT("Audio page"), Pages->GetActiveWidgetIndex(), 1);
				for (const FName Tab : {FName(TEXT("Controls")), FName(TEXT("Gameplay")), FName(TEXT("Accessibility")), FName(TEXT("Credits")), FName(TEXT("Profile"))})
				{ Panel->SelectTab(Tab); TestEqual(TEXT("Placeholder page"), Pages->GetActiveWidgetIndex(), 2); }
				Slider->SetValue(0.25f); Slider->OnValueChanged.Broadcast(0.25f);
				TestEqual(TEXT("Draft does not alter settings"), Settings->MasterVolume, 0.8f);
				TestTrue(TEXT("Draft enables Apply"), Apply->GetIsEnabled()); TestFalse(TEXT("Percentage label populated"), Value->GetText().IsEmpty());
				Panel->CloseSettings(); TestEqual(TEXT("Closing discards unapplied draft"), Settings->MasterVolume, 0.8f);
			}
		}
	}
	UWorld* World = Instance->GetWorld(); Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerFrontEndExperienceIsolation, "Ter.FrontEnd.ExperienceIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerFrontEndExperienceIsolation::RunTest(const FString&)
{
	auto AddExtensionsAction = TStrongObjectPtr<UTerGameFeatureAction_AddTerUIExtensions>(
		NewObject<UTerGameFeatureAction_AddTerUIExtensions>());
	TestNotNull(TEXT("Additive GameFeature UI action is constructible"), AddExtensionsAction.Get());
	TestFalse(
		TEXT("Additive GameFeature UI action does not own Experience policy activation"),
		AddExtensionsAction->IsA<UTerExperienceActionAsync>());

	UClass* ExperienceClass = LoadClass<UTerExperienceDefinition>(nullptr, TEXT("/Game/Ter/Experiences/B_UITestExperience.B_UITestExperience_C"));
	UClass* PolicyClass = LoadClass<UTerUIPolicy>(nullptr, TEXT("/Game/Ter/UI/Tests/BP_TerUITestPolicy.BP_TerUITestPolicy_C"));
	if (!TestNotNull(TEXT("UI test Experience"), ExperienceClass) || !TestNotNull(TEXT("UI test Policy"), PolicyClass)) { return false; }
	auto* Experience = ExperienceClass->GetDefaultObject<UTerExperienceDefinition>();
	TestEqual(TEXT("UI test has one policy activation Action"), Experience->Actions.Num(), 1);
	FAssetBundleData Bundles;
	for (UGameFeatureAction* Action : Experience->Actions)
	{
		if (Action) { Action->AddAdditionalAssetBundleData(Bundles); }
	}
	const FAssetBundleEntry* Client = Bundles.FindEntry(UGameFeaturesSubsystemSettings::LoadStateClient);
	if (TestNotNull(TEXT("Client bundle"), Client))
	{
		for (const TCHAR* Path : {TEXT("/Game/Ter/UI/Tests/BP_TerUITestPolicy.BP_TerUITestPolicy_C"),
			TEXT("/Game/Ter/UI/WBP_TerUIRootLayout.WBP_TerUIRootLayout_C"),
			TEXT("/Game/Ter/UI/FrontEnd/WBP_TerUIFrontEndScreen.WBP_TerUIFrontEndScreen_C"),
			TEXT("/Game/Ter/UI/FrontEnd/WBP_MainMenu.WBP_MainMenu_C"),
			TEXT("/Game/Ter/UI/Fonts/Preload/DA_FontPreload_Display.DA_FontPreload_Display"),
			TEXT("/Game/Ter/UI/Fonts/FNT_Display.FNT_Display")})
		{ TestTrue(FString::Printf(TEXT("Client preloads %s"), Path), Client->AssetPaths.Contains(FTopLevelAssetPath(Path))); }
	}
	for (const TCHAR* Path : {TEXT("/Game/Ter/Experiences/B_MainExperience.B_MainExperience_C"), TEXT("/Game/Ter/Experiences/B_MainMenuExperience.B_MainMenuExperience_C")})
	{
		UClass* External = LoadClass<UTerExperienceDefinition>(nullptr, Path);
		if (TestNotNull(TEXT("External Experience"), External))
		{ TestFalse(TEXT("External Experience does not activate UI test policy"), External->GetDefaultObject<UTerExperienceDefinition>()->Actions.ContainsByPredicate(
			[](const UGameFeatureAction* Action) { return Action && Action->IsA<UTerGameFeatureAction_ActivateTerUI>(); })); }
	}
	return true;
}

#endif
