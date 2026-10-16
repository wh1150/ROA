#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITORONLY_DATA

#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/FrontEnd/TerMainMenuWidget.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/FrontEnd/TerStepSlider.h"
#include "UI/TerUIPolicy.h"
#include "UI/TerUIRootLayout.h"
#include "UI/TerUITagList.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerGameFeatureAction_ActivateTerUI.h"
#include "GameModes/TerGameFeatureAction_AddTerUIExtensions.h"
#include "GameModes/TerUserFacingExperienceDefinition.h"
#include "GameFeaturesSubsystemSettings.h"
#include "AssetRegistry/AssetBundleData.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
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
	Temporary->SetInputChordBinding(TEXT("TestAction"), 0, false, EKeys::K, {EKeys::LeftControl, EKeys::LeftShift});
	const FTerInputChordBinding* Chord = Temporary->FindInputChordBinding(TEXT("TestAction"), 0, false);
	if (TestNotNull(TEXT("Keyboard chord is stored"), Chord))
	{
		TestEqual(TEXT("Chord base key"), Chord->BaseKey, EKeys::K);
		TestEqual(TEXT("Chord modifier count"), Chord->Modifiers.Num(), 2);
	}
	TestFalse(TEXT("Keyboard placeholder is not a gamepad key"), UTerGameUserSettings::GetChordPlaceholderKey(false).IsGamepadKey());
	TestTrue(TEXT("Gamepad placeholder preserves device filtering"), UTerGameUserSettings::GetChordPlaceholderKey(true).IsGamepadKey());
	Temporary->ClearInputChordBindings();
	TestEqual(TEXT("Chord reset clears metadata"), Temporary->InputChordBindings.Num(), 0);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerFrontEndAssets, "Ter.FrontEnd.AssetBindingsAndDraft",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerFrontEndAssets::RunTest(const FString&)
{
	UClass* MainClass = LoadClass<UTerMainMenuWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/WBP_MainMenu.WBP_MainMenu_C"));
	UClass* SettingsClass = LoadClass<UTerSettingsWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/WBP_Options.WBP_Options_C"));
	if (!TestNotNull(TEXT("Main menu class"), MainClass) || !TestNotNull(TEXT("Options class"), SettingsClass)) { return false; }
	const auto* MainDefaults = MainClass->GetDefaultObject<UTerMainMenuWidget>();
	TestEqual(TEXT("Options class is linked"), MainDefaults->SettingsWidgetClass.Get(), SettingsClass);
	TestFalse(TEXT("Production Start travels to its configured world"), MainDefaults->bStartInCurrentLevel);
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
	auto Settings = TStrongObjectPtr<UTerGameUserSettings>(NewObject<UTerGameUserSettings>());
	Settings->SetScreenResolution(FIntPoint(1920, 1080)); Settings->SetFullscreenMode(EWindowMode::WindowedFullscreen);
	Settings->SetOverallScalabilityLevel(2); Settings->SetFrameRateLimit(60.f); Settings->MusicVolume = 1.f;
	{
		TGuardValue<TObjectPtr<UGameUserSettings>> Guard(GEngine->GameUserSettings, Settings.Get());
		auto Panel = TStrongObjectPtr<UTerSettingsWidget>(CreateWidget<UTerSettingsWidget>(Instance.Get(), SettingsClass));
		if (TestNotNull(TEXT("Options widget"), Panel.Get()))
		{
			Panel->TakeWidget(); Panel->ActivateWidget();
			auto* Pages = Cast<UWidgetSwitcher>(Panel->WidgetTree->FindWidget(TEXT("SettingsPages")));
			auto* Slider = Cast<UTerStepSlider>(Panel->WidgetTree->FindWidget(TEXT("MusicVolume")));
			auto* Value = Cast<UTextBlock>(Panel->WidgetTree->FindWidget(TEXT("MusicValue")));
			auto* Apply = Cast<UButton>(Panel->WidgetTree->FindWidget(TEXT("ApplyButton")));
			auto* Bindings = Cast<UVerticalBox>(Panel->WidgetTree->FindWidget(TEXT("KeyBindingsList")));
			auto* SettingsScroll = Cast<UScrollBox>(Panel->WidgetTree->FindWidget(TEXT("SettingsScroll")));
			auto* ControlsRight = Panel->WidgetTree->FindWidget(TEXT("ControlsRightPanel"));
			auto* RebindModal = Panel->WidgetTree->FindWidget(TEXT("RebindModal"));
			auto* ResetProgress = Cast<UProgressBar>(Panel->WidgetTree->FindWidget(TEXT("ResetHoldProgress")));
			auto* PreviousIcon = Cast<UTerKeyHintWidget>(Panel->WidgetTree->FindWidget(TEXT("TabPreviousHint")));
			auto* NextIcon = Cast<UTerKeyHintWidget>(Panel->WidgetTree->FindWidget(TEXT("TabNextHint")));
			auto* BackHint = Cast<UTerKeyHintWidget>(Panel->WidgetTree->FindWidget(TEXT("BackHint")));
			auto* TabScreen = Cast<UButton>(Panel->WidgetTree->FindWidget(TEXT("TabScreen")));
			auto* LeftModifier = Cast<UTextBlock>(Panel->WidgetTree->FindWidget(TEXT("GamepadModifierLeft")));
			auto* RightModifier = Cast<UTextBlock>(Panel->WidgetTree->FindWidget(TEXT("GamepadModifierRight")));
			if (TestNotNull(TEXT("Pages bound"), Pages) && TestNotNull(TEXT("Volume bound"), Slider)
				&& TestNotNull(TEXT("Value label"), Value) && TestNotNull(TEXT("Apply button"), Apply)
				&& TestNotNull(TEXT("Key bindings container"), Bindings)
				&& TestNotNull(TEXT("Settings scroll"), SettingsScroll)
				&& TestNotNull(TEXT("Controls detail panel"), ControlsRight)
				&& TestNotNull(TEXT("Rebind modal"), RebindModal)
				&& TestNotNull(TEXT("Reset hold progress"), ResetProgress)
				&& TestNotNull(TEXT("Previous tab icon"), PreviousIcon)
				&& TestNotNull(TEXT("Next tab icon"), NextIcon)
				&& TestNotNull(TEXT("Back key hint"), BackHint)
				&& TestNotNull(TEXT("Screen tab"), TabScreen)
				&& TestNotNull(TEXT("Left modifier layer"), LeftModifier)
				&& TestNotNull(TEXT("Right modifier layer"), RightModifier))
			{
				TestNotNull(TEXT("Keyboard Q glyph loads"), LoadObject<UTexture2D>(nullptr,
					TEXT("/Game/Ter/UI/Foundation/Texture/Controller_Icon/Keyboard___Mouse/Default/keyboard_q.keyboard_q")));
				TestNotNull(TEXT("Keyboard E glyph loads"), LoadObject<UTexture2D>(nullptr,
					TEXT("/Game/Ter/UI/Foundation/Texture/Controller_Icon/Keyboard___Mouse/Default/keyboard_e.keyboard_e")));
				for (const ETerUIKeyHint Hint : {ETerUIKeyHint::Back, ETerUIKeyHint::Confirm, ETerUIKeyHint::Reset, ETerUIKeyHint::TabPrevious, ETerUIKeyHint::TabNext})
				{
					TestNotNull(TEXT("Keyboard hint glyph loads"), TerUIKeyIcons::LoadIcon(Hint, ECommonInputType::MouseAndKeyboard, FString()));
					TestNotNull(TEXT("Xbox hint glyph loads"), TerUIKeyIcons::LoadIcon(Hint, ECommonInputType::Gamepad, FString()));
					TestNotNull(TEXT("PlayStation hint glyph loads"), TerUIKeyIcons::LoadIcon(Hint, ECommonInputType::Gamepad, TEXT("PS5")));
				}
				TestNotNull(TEXT("Xbox controller picture loads"), LoadObject<UTexture2D>(nullptr,
					TEXT("/Game/Ter/UI/Foundation/Texture/Controller_Icon/Xbox_Series/Default/controller_xboxseries.controller_xboxseries")));
				TestFalse(TEXT("Category tabs never take focus"), TabScreen->GetIsFocusable());
				const auto ActivePageName = [Pages]() { return Pages->GetActiveWidget() ? Pages->GetActiveWidget()->GetFName() : NAME_None; };
				TestEqual(TEXT("Screen is initial page"), ActivePageName(), FName(TEXT("ScreenPage")));
				const TArray<TPair<FName, FName>> TabPages{{TEXT("Language"), TEXT("LanguagePage")}, {TEXT("Gameplay"), TEXT("PlaceholderPage")},
					{TEXT("Camera"), TEXT("CameraPage")}, {TEXT("Screen"), TEXT("ScreenPage")}, {TEXT("Audio"), TEXT("AudioPage")},
					{TEXT("Misc"), TEXT("PlaceholderPage")}, {TEXT("Controls"), TEXT("ControlsPage")}};
				for (const TPair<FName, FName>& TabPage : TabPages)
				{
					Panel->SelectTab(TabPage.Key);
					TestEqual(FString::Printf(TEXT("%s page"), *TabPage.Key.ToString()), ActivePageName(), TabPage.Value);
				}
				Slider->SetStep(3, true);
				TestEqual(TEXT("Draft does not alter settings"), Settings->MusicVolume, 1.f);
				TestTrue(TEXT("Draft enables Apply"), Apply->GetIsEnabled());
				TestEqual(TEXT("Step label populated"), Value->GetText().ToString(), FString(TEXT("3")));
				Panel->CloseSettings(); TestEqual(TEXT("Closing discards unapplied draft"), Settings->MusicVolume, 1.f);
			}
		}
	}
	UWorld* World = Instance->GetWorld(); Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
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
			TEXT("/Game/Ter/UI/FrontEnd/WBP_MainMenu.WBP_MainMenu_C"),
			TEXT("/Game/Ter/UI/Fonts/Preload/DA_FontPreload_Display.DA_FontPreload_Display"),
			TEXT("/Game/Ter/UI/Fonts/FNT_Display.FNT_Display")})
		{ TestTrue(FString::Printf(TEXT("Client preloads %s"), Path), Client->AssetPaths.Contains(FTopLevelAssetPath(Path))); }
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
				FTopLevelAssetPath(TEXT("/Game/Ter/UI/FrontEnd/WBP_MainMenu.WBP_MainMenu_C"))));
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
