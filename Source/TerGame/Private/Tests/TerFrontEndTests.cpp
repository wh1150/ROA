#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITORONLY_DATA

#include "UI/FrontEnd/TerConfirmDialogWidget.h"
#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/FrontEnd/TerMainMenuWidget.h"
#include "UI/FrontEnd/TerMenuTabWidget.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerStepSlider.h"
#include "UI/TerUIPolicy.h"
#include "UI/TerUIRootLayout.h"
#include "UI/TerUITagList.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/Style/TerUIStyleSettings.h"
#include "Sound/SoundClass.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerGameFeatureAction_ActivateTerUI.h"
#include "GameModes/TerGameFeatureAction_AddTerUIExtensions.h"
#include "GameModes/TerUserFacingExperienceDefinition.h"
#include "GameFeaturesSubsystemSettings.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Player/Input/TerInputConfig.h"
#include "Player/Input/TerInputSettings.h"
#include "AssetRegistry/AssetBundleData.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/DynamicEntryBox.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerSettingsClassConfigured, "Ter.FrontEnd.SettingsClassConfigured",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerSettingsClassConfigured::RunTest(const FString&)
{
	auto* Settings = Cast<UTerGameUserSettings>(UGameUserSettings::GetGameUserSettings());
	if (!TestNotNull(TEXT("Engine uses UTerGameUserSettings"), Settings)) { return false; }
	auto Temporary = TStrongObjectPtr<UTerGameUserSettings>(NewObject<UTerGameUserSettings>());
	Temporary->MouseSensitivity = -4.f; Temporary->GamepadSensitivity = 99.f;
	Temporary->GamepadDeadZone = std::numeric_limits<float>::quiet_NaN(); Temporary->VibrationIntensity = 2.f;
	Temporary->SanitizeInputSettings();
	TestEqual(TEXT("Mouse sensitivity clamps"), Temporary->MouseSensitivity, 0.25f);
	TestEqual(TEXT("Gamepad sensitivity clamps"), Temporary->GamepadSensitivity, 3.f);
	TestEqual(TEXT("Invalid dead zone is repaired"), Temporary->GamepadDeadZone, 0.15f);
	TestEqual(TEXT("Vibration clamps"), Temporary->VibrationIntensity, 1.f);
	Temporary->ApplyGraphicsMode(ETerGraphicsMode::Low);
	TestEqual(TEXT("Low preset quality"), Temporary->GetOverallScalabilityLevel(), 1);
	Temporary->ApplyGraphicsMode(ETerGraphicsMode::High);
	TestEqual(TEXT("High preset quality"), Temporary->GetOverallScalabilityLevel(), 3);
	Temporary->Brightness = 9.f; Temporary->MonitorIndex = -7; Temporary->SanitizeDisplaySettings();
	TestEqual(TEXT("Brightness clamps"), Temporary->Brightness, 2.7f);
	TestEqual(TEXT("Invalid monitor resets"), Temporary->MonitorIndex, static_cast<int32>(INDEX_NONE));
	Temporary->LookSpeedX = 0.f; Temporary->LookSpeedY = std::numeric_limits<float>::quiet_NaN(); Temporary->CameraZoomSpeed = 4.f;
	Temporary->SanitizeCameraSettings();
	TestEqual(TEXT("Look speed X clamps"), Temporary->LookSpeedX, 0.25f);
	TestEqual(TEXT("Invalid look speed Y is repaired"), Temporary->LookSpeedY, 1.f);
	TestEqual(TEXT("Zoom speed clamps"), Temporary->CameraZoomSpeed, 1.5f);
	TestTrue(TEXT("UI sounds have a class separate from world effects"),
		UTerUIStyleSettings::Get().UISoundClass.ToSoftObjectPath() != Temporary->EffectsSoundClass.ToSoftObjectPath());
	TestNotNull(TEXT("UI sound class loads"), UTerUIStyleSettings::Get().UISoundClass.LoadSynchronous());
	return true;
}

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerFrontEndAssets, "Ter.FrontEnd.AssetBindingsAndImmediateApply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerFrontEndAssets::RunTest(const FString&)
{
	UClass* MainClass = LoadClass<UTerMainMenuWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/PauseMenu/WBP_MainMenu.WBP_MainMenu_C"));
	UClass* SettingsClass = LoadClass<UTerSettingsWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/PauseMenu/WBP_Options.WBP_Options_C"));
	if (!TestNotNull(TEXT("Main menu class"), MainClass) || !TestNotNull(TEXT("Options class"), SettingsClass)) { return false; }
	const auto* MainDefaults = MainClass->GetDefaultObject<UTerMainMenuWidget>();
	TestEqual(TEXT("Options class is linked"), MainDefaults->SettingsWidgetClass.Get(), SettingsClass);
	TestFalse(TEXT("Production Start travels to its configured world"), MainDefaults->bStartInCurrentLevel);
	TestNotNull(TEXT("Reset warning dialog is linked"), SettingsClass->GetDefaultObject<UTerSettingsWidget>()->ConfirmDialogClass.Get());
	// The key list reads its IMCs from the project setting and each action's description from the IA.
	const UTerInputConfig* InputData = GetDefault<UTerInputSettings>()->PlayerInputConfig.LoadSynchronous();
	if (TestNotNull(TEXT("Key list input config is set"), InputData))
	{
		TestFalse(TEXT("Key list input config has mapping contexts"), InputData->DefaultMappings.IsEmpty());
		bool bAnyDescription = false;
		for (const FTerInputMappingContextAndPriority& Mapping : InputData->DefaultMappings)
		{
			if (!TestNotNull(TEXT("Key list mapping context loads"), Mapping.InputMapping.Get())) { continue; }
			for (const FEnhancedActionKeyMapping& Key : Mapping.InputMapping->GetMappings())
			{
				bAnyDescription |= Key.Action && !Key.Action->ActionDescription.IsEmpty();
			}
		}
		TestTrue(TEXT("Remappable actions carry their description"), bAnyDescription);
	}
	if (const UTerUserFacingExperienceDefinition* StartExperience = MainDefaults->StartExperience.Get())
	{
		TestEqual(TEXT("Start map is Matrix XI demo"), StartExperience->MapID.ToString(),
			FString(TEXT("Map:/Game/Reconstruction/Maps/Art/BG/Demo_Baked/Matrix_XI_Demo_P_Baked")));
		TestEqual(TEXT("Start Experience is gameplay Experience"), StartExperience->ExperienceID.ToString(),
			FString(TEXT("TerExperienceDefinition:B_MainExperience")));
	}
	else
	{
		AddError(TEXT("Production Start Experience is linked"));
	}
	auto Instance = TStrongObjectPtr<UGameInstance>(NewObject<UGameInstance>(GEngine)); Instance->InitializeStandalone();
	// Start from the current user values so applying the panel changes nothing in the editor, and save to a temporary INI.
	auto Settings = TStrongObjectPtr<UTerGameUserSettings>(NewObject<UTerGameUserSettings>());
	Settings->LoadSettings(true);
	Settings->MusicVolume = 1.f;
	const FString TestFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("FrontEnd/OptionsPanelTest.ini"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(TestFile), true);
	{
		TGuardValue<FString> IniGuard(GGameUserSettingsIni, TestFile);
		TGuardValue<TObjectPtr<UGameUserSettings>> Guard(GEngine->GameUserSettings, Settings.Get());
		auto Panel = TStrongObjectPtr<UTerSettingsWidget>(CreateWidget<UTerSettingsWidget>(Instance.Get(), SettingsClass));
		if (TestNotNull(TEXT("Options widget"), Panel.Get()))
		{
			Panel->TakeWidget(); Panel->ActivateWidget();
			auto* Pages = Cast<UWidgetSwitcher>(Panel->WidgetTree->FindWidget(TEXT("SettingsPages")));
			auto* AudioPage = Cast<UUserWidget>(Panel->WidgetTree->FindWidget(TEXT("AudioPage")));
			auto* ScreenPage = Cast<UUserWidget>(Panel->WidgetTree->FindWidget(TEXT("ScreenPage")));
			auto* ControlsPage = Cast<UUserWidget>(Panel->WidgetTree->FindWidget(TEXT("ControlsPage")));
			auto* CategoryTabs = Cast<UUserWidget>(Panel->WidgetTree->FindWidget(TEXT("CategoryTabs")));
			auto* MusicRow = AudioPage ? Cast<UTerSettingsOptionRow>(AudioPage->GetWidgetFromName(TEXT("MusicVolume"))) : nullptr;
			auto* GraphicsRow = ScreenPage ? Cast<UTerSettingsOptionRow>(ScreenPage->GetWidgetFromName(TEXT("GraphicsMode"))) : nullptr;
			auto* Slider = MusicRow ? Cast<UTerStepSlider>(MusicRow->GetControl()) : nullptr;
			auto* Value = MusicRow ? MusicRow->GetValueText() : nullptr;
			auto* GraphicsMode = GraphicsRow ? Cast<UTerSettingsChoiceButton>(GraphicsRow->GetControl()) : nullptr;
			auto* Bindings = ControlsPage ? Cast<UDynamicEntryBox>(ControlsPage->GetWidgetFromName(TEXT("KeyBindingsList"))) : nullptr;
			auto* SettingsScroll = Cast<UScrollBox>(Panel->WidgetTree->FindWidget(TEXT("SettingsScroll")));
			auto* DescriptionTitle = Cast<UTextBlock>(Panel->WidgetTree->FindWidget(TEXT("DescriptionTitle")));
			auto* DescriptionText = Cast<UTextBlock>(Panel->WidgetTree->FindWidget(TEXT("DescriptionText")));
			auto* ChoicePopup = Panel->WidgetTree->FindWidget(TEXT("ChoicePopup"));
			auto* RebindModal = Panel->WidgetTree->FindWidget(TEXT("RebindModal"));
			auto* Diagram = ControlsPage ? ControlsPage->GetWidgetFromName(TEXT("ControllerDiagram")) : nullptr;
			auto* BackHint = Cast<UTerKeyHintWidget>(Panel->WidgetTree->FindWidget(TEXT("BackHint")));
			auto* ResetAllHint = Cast<UTerKeyHintWidget>(Panel->WidgetTree->FindWidget(TEXT("ResetAllHint")));
			auto* ResetHint = Cast<UTerKeyHintWidget>(Panel->WidgetTree->FindWidget(TEXT("ResetHint")));
			auto* ConfirmHint = Cast<UTerKeyHintWidget>(Panel->WidgetTree->FindWidget(TEXT("ConfirmHint")));
			auto* ScreenTab = CategoryTabs ? Cast<UTerMenuTabWidget>(CategoryTabs->GetWidgetFromName(TEXT("TabScreen"))) : nullptr;
			auto* TabScreen = ScreenTab ? ScreenTab->GetButton() : nullptr;
			if (TestNotNull(TEXT("Pages bound"), Pages) && TestNotNull(TEXT("Volume bound"), Slider)
				&& TestNotNull(TEXT("Value label"), Value) && TestNotNull(TEXT("Graphics choice"), GraphicsMode)
				&& TestNotNull(TEXT("Key bindings container"), Bindings)
				&& TestNotNull(TEXT("Settings scroll"), SettingsScroll)
				&& TestNotNull(TEXT("Description title"), DescriptionTitle) && TestNotNull(TEXT("Description text"), DescriptionText)
				&& TestNotNull(TEXT("Option popup"), ChoicePopup)
				&& TestNotNull(TEXT("Rebind modal"), RebindModal)
				&& TestNotNull(TEXT("Controller diagram"), Diagram)
				&& TestNotNull(TEXT("Back key hint"), BackHint) && TestNotNull(TEXT("Reset all key hint"), ResetAllHint)
				&& TestNotNull(TEXT("Reset category key hint"), ResetHint) && TestNotNull(TEXT("Select key hint"), ConfirmHint)
				&& TestNotNull(TEXT("Screen category"), TabScreen))
			{
				TestTrue(TEXT("Categories take focus"), TabScreen->GetIsFocusable());
				TestFalse(TEXT("Option popup starts closed"), Panel->IsChoicePopupOpen());
				TestEqual(TEXT("Graphics preset has four options"), GraphicsMode->GetOptionCount(), 4);
				const auto ActivePageName = [Pages]() { return Pages->GetActiveWidget() ? Pages->GetActiveWidget()->GetFName() : NAME_None; };
				TestEqual(TEXT("First category is initial page"), ActivePageName(), FName(TEXT("LanguagePage")));
				TestFalse(TEXT("Category description shown"), DescriptionText->GetText().IsEmpty());
				const TArray<TPair<FName, FName>> TabPages{{TEXT("Language"), TEXT("LanguagePage")}, {TEXT("Gameplay"), TEXT("PlaceholderPage")},
					{TEXT("Camera"), TEXT("CameraPage")}, {TEXT("Screen"), TEXT("ScreenPage")}, {TEXT("Audio"), TEXT("AudioPage")},
					{TEXT("Misc"), TEXT("PlaceholderPage")}, {TEXT("Controls"), TEXT("ControlsPage")}};
				for (const TPair<FName, FName>& TabPage : TabPages)
				{
					Panel->SelectTab(TabPage.Key);
					TestEqual(FString::Printf(TEXT("%s page"), *TabPage.Key.ToString()), ActivePageName(), TabPage.Value);
				}
				// --- 탭을 다시 열면 행을 새로 만들지 않고 DynamicEntryBox 풀의 엔트리 위젯을 재사용한다.
				const TArray<UUserWidget*> OriginalBindingRows = Bindings->GetAllEntries();
				Panel->SelectTab(TEXT("Controls"));
				const TArray<UUserWidget*> ReopenedBindingRows = Bindings->GetAllEntries();
				TestEqual(TEXT("Controls tab reuses the key binding row count"), ReopenedBindingRows.Num(), OriginalBindingRows.Num());
				for (int32 Index = 0; Index < ReopenedBindingRows.Num(); ++Index)
				{
					TestTrue(FString::Printf(TEXT("Controls tab reuses key binding row %d"), Index),
						OriginalBindingRows.Contains(ReopenedBindingRows[Index]));
				}
				Panel->SelectTab(TEXT("Audio"));
				Slider->SetStep(3, true);
				TestEqual(TEXT("A change applies immediately"), Settings->MusicVolume, 0.3f, 0.001f);
				TestEqual(TEXT("Step label populated"), Value->GetText().ToString(), FString(TEXT("3")));
				auto Saved = TStrongObjectPtr<UTerGameUserSettings>(NewObject<UTerGameUserSettings>());
				Saved->LoadConfig(UTerGameUserSettings::StaticClass(), *TestFile);
				TestEqual(TEXT("A change is saved"), Saved->MusicVolume, 0.3f, 0.001f);
				Panel->ResetToDefaults(false);
				TestEqual(TEXT("Category reset restores the default"), Settings->MusicVolume, 1.f);
				TestEqual(TEXT("Category reset updates the slider"), Slider->GetStep(), 10);
				Panel->CloseSettings();
			}
		}
	}
	IFileManager::Get().Delete(*TestFile);
	UWorld* World = Instance->GetWorld(); Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPIEKeepsEditorSettings, "Ter.FrontEnd.PIEKeepsEditorSettings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPIEKeepsEditorSettings::RunTest(const FString&)
{
	if (!GIsEditor) { AddInfo(TEXT("Editor-only behaviour.")); return true; }
	// Language: the editor culture stays; only game text is previewed.
	const FString EditorCulture = FInternationalization::Get().GetCurrentCulture()->GetName();
	const FString Target = EditorCulture.StartsWith(TEXT("ko")) ? TEXT("en") : TEXT("ko");
	UTerPIESettingsSubsystem::ApplyGameCulture(nullptr, Target);
	TestEqual(TEXT("Editor culture is unchanged"), FInternationalization::Get().GetCurrentCulture()->GetName(), EditorCulture);
	FTextLocalizationManager::Get().DisableGameLocalizationPreview();

	// Brightness: only game viewports get the gamma; the engine gamma the editor viewports render with stays.
	const float EditorGamma = GEngine->DisplayGamma;
	UTerGameUserSettings::ApplyDisplayGamma(EditorGamma + 0.3f);
	TestEqual(TEXT("Editor gamma is unchanged"), GEngine->DisplayGamma, EditorGamma);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerStepSliderSteps, "Ter.FrontEnd.StepSlider",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerStepSliderSteps::RunTest(const FString&)
{
	auto Slider = TStrongObjectPtr<UTerStepSlider>(NewObject<UTerStepSlider>());
	Slider->MinValue = 0.25f; Slider->MaxValue = 1.75f; Slider->NumSteps = 10;
	Slider->SetValue(1.f);
	TestEqual(TEXT("Default sensitivity sits on the middle step"), Slider->GetStep(), 5);
	TestEqual(TEXT("Middle step maps back to 1.0"), Slider->GetValue(), 1.f);
	Slider->SetStep(12);
	TestEqual(TEXT("Step clamps to the maximum"), Slider->GetStep(), 10);
	Slider->SetStep(-3);
	TestEqual(TEXT("Step clamps to zero"), Slider->GetStep(), 0);
	TestEqual(TEXT("Leading edge selects zero"), UTerStepSlider::StepFromLocalX(2.f, 300.f, 10), 0);
	TestEqual(TEXT("Cursor over the third pip fills three"), UTerStepSlider::StepFromLocalX(75.f, 300.f, 10), 3);
	TestEqual(TEXT("Right edge fills all"), UTerStepSlider::StepFromLocalX(300.f, 300.f, 10), 10);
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
			TEXT("/Game/Ter/UI/FrontEnd/PauseMenu/WBP_MainMenu.WBP_MainMenu_C"),
			TEXT("/Game/Ter/UI/Fonts/Preload/DA_FontPreload_Display.DA_FontPreload_Display"),
			TEXT("/Game/Ter/UI/Fonts/FNT_Display.FNT_Display")})
		{ TestTrue(FString::Printf(TEXT("Client preloads %s"), Path), Client->AssetPaths.Contains(FTopLevelAssetPath(Path))); }
		TArray<FSoftObjectPath> StylePaths;
		UTerUIStyleSettings::Get().GetPreloadPaths(StylePaths);
		TestEqual(TEXT("Client preloads every configured UI style dependency"), StylePaths.Num(), 14);
		for (const FSoftObjectPath& Path : StylePaths)
		{
			TestTrue(FString::Printf(TEXT("Client preloads UI style %s"), *Path.ToString()),
				Client->AssetPaths.Contains(Path.GetAssetPath()));
		}
		TArray<FSoftObjectPath> InputIconPaths;
		TerUIKeyIcons::GetPreloadPaths(InputIconPaths);
		TestEqual(TEXT("Seven direction hint types are configured"), GetDefault<UTerKeyHintWidget>()->DirectionIcons.Num(), 7);
		for (const FSoftObjectPath& Path : InputIconPaths)
		{
			TestTrue(FString::Printf(TEXT("Client preloads input hint %s"), *Path.ToString()),
				Client->AssetPaths.Contains(Path.GetAssetPath()));
		}
		const FSoftObjectPath PlayerInputConfigPath =
			GetDefault<UTerInputSettings>()->PlayerInputConfig.ToSoftObjectPath();
		TestTrue(TEXT("Client preloads the player input config"),
			Client->AssetPaths.Contains(PlayerInputConfigPath.GetAssetPath()));
	}
	UClass* GameplayExperienceClass = LoadClass<UTerExperienceDefinition>(nullptr,
		TEXT("/Game/Ter/Experiences/B_MainExperience.B_MainExperience_C"));
	if (TestNotNull(TEXT("Gameplay Experience"), GameplayExperienceClass))
	{
		auto* GameplayExperience = GameplayExperienceClass->GetDefaultObject<UTerExperienceDefinition>();
		TestTrue(TEXT("Gameplay Experience activates gameplay UI"),
			GameplayExperience->Actions.ContainsByPredicate(
				[](const UGameFeatureAction* Action) { return Action && Action->IsA<UTerGameFeatureAction_ActivateTerUI>(); }));
		FAssetBundleData GameplayBundles;
		for (UGameFeatureAction* Action : GameplayExperience->Actions)
		{
			if (Action) { Action->AddAdditionalAssetBundleData(GameplayBundles); }
		}
		if (const FAssetBundleEntry* GameplayClient = GameplayBundles.FindEntry(UGameFeaturesSubsystemSettings::LoadStateClient))
		{
			TestFalse(TEXT("Gameplay UI excludes front-end screen"), GameplayClient->AssetPaths.Contains(
				FTopLevelAssetPath(TEXT("/Game/Ter/UI/FrontEnd/WBP_TerUIFrontEndScreen.WBP_TerUIFrontEndScreen_C"))));
			TestFalse(TEXT("Gameplay UI excludes main menu"), GameplayClient->AssetPaths.Contains(
				FTopLevelAssetPath(TEXT("/Game/Ter/UI/FrontEnd/PauseMenu/WBP_MainMenu.WBP_MainMenu_C"))));
		}
	}

	UClass* MainMenuExperienceClass = LoadClass<UTerExperienceDefinition>(nullptr,
		TEXT("/Game/Ter/Experiences/B_MainMenuExperience.B_MainMenuExperience_C"));
	if (TestNotNull(TEXT("Main menu Experience"), MainMenuExperienceClass))
	{
		TestTrue(TEXT("Main menu Experience activates front-end UI"),
			MainMenuExperienceClass->GetDefaultObject<UTerExperienceDefinition>()->Actions.ContainsByPredicate(
				[](const UGameFeatureAction* Action) { return Action && Action->IsA<UTerGameFeatureAction_ActivateTerUI>(); }));
	}
	return true;
}

#endif
