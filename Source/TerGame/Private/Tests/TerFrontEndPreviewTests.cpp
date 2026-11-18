#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITORONLY_DATA

#include "UI/FrontEnd/TerConfirmDialogWidget.h"
#include "UI/FrontEnd/TerControllerDiagramWidget.h"
#include "UI/FrontEnd/TerGameUserSettings.h"
#include "UI/FrontEnd/TerLoadingScreenWidget.h"
#include "UI/FrontEnd/TerMainMenuWidget.h"
#include "UI/FrontEnd/TerPauseMenuWidget.h"
#include "UI/FrontEnd/TerSaveSlotPopupWidget.h"
#include "UI/FrontEnd/TerSystemMenuWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CheckBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "UI/Style/TerUIPanelFrame.h"
#include "UI/Style/TerUISkinWidget.h"
#include "UI/Style/TerUIStyleSettings.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "ShaderCompiler.h"
#include "Framework/Application/SlateApplication.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	/** Renders a widget offscreen (no viewport or desktop capture) and saves it as a PNG. */
	/**
	 * UMG keeps its Slate widget weakly, so callers that draw a widget more than once must hold the returned
	 * reference; otherwise the next draw rebuilds it and runs NativeConstruct again.
	 */
	bool SaveWidgetPreview(const TSharedRef<SWidget>& Slate, const FVector2D Size, const FString& File)
	{
		FWidgetRenderer Renderer(false, false);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(Size, TF_Bilinear, false);
		// The first passes resolve layout and tick-driven state; the last one is saved.
		for (int32 Pass = 0; Pass < 30; ++Pass)
		{
			// UMG animations advance on Slate's pre-tick and flush on its post-tick; an offscreen draw raises neither.
			FSlateApplication::Get().OnPreTick().Broadcast(0.016f);
			Renderer.DrawWidget(Target, Slate, Size, 0.016f);
			FSlateApplication::Get().OnPostTick().Broadcast(0.016f);
			// Materials request their shaders on first draw; finish them so later passes draw the real material.
			FlushRenderingCommands();
			if (GShaderCompilingManager) { GShaderCompilingManager->FinishAllCompilation(); }
		}
		FlushRenderingCommands();
		FImage Image;
		return FImageUtils::GetRenderTargetImage(Target, Image) && FImageUtils::SaveImageByExtension(*File, Image);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerFrontEndRenderPreviews, "Ter.FrontEnd.RenderPreviews",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerFrontEndRenderPreviews::RunTest(const FString&)
{
	if (!FApp::CanEverRender()) { AddInfo(TEXT("Rendering is disabled (NullRHI); previews skipped.")); return true; }
	const FString Folder = FPaths::ProjectSavedDir() / TEXT("FrontEnd/Previews");
	IFileManager::Get().MakeDirectory(*Folder, true);
	auto Instance = TStrongObjectPtr<UGameInstance>(NewObject<UGameInstance>(GEngine)); Instance->InitializeStandalone();
	auto Settings = TStrongObjectPtr<UTerGameUserSettings>(NewObject<UTerGameUserSettings>());
	Settings->LoadSettings(true);
	const FString TestIni = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("FrontEnd/PreviewTest.ini"));
	{
		TGuardValue<FString> IniGuard(GGameUserSettingsIni, TestIni);
		TGuardValue<TObjectPtr<UGameUserSettings>> Guard(GEngine->GameUserSettings, Settings.Get());

		// Controller drawing with the default player bindings, for each layout.
		if (UClass* DiagramClass = LoadClass<UTerControllerDiagramWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/Common/WBP_ControllerDiagram.WBP_ControllerDiagram_C")))
		{
			auto Diagram = TStrongObjectPtr<UTerControllerDiagramWidget>(CreateWidget<UTerControllerDiagramWidget>(Instance.Get(), DiagramClass));
			// Drawn over the options backdrop color so white outlines and dark button bases read as in game.
			const TSharedRef<SWidget> DiagramSlate = SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 1.f))
				.Padding(0.f)
				[Diagram->TakeWidget()];
			const auto Entry = [](const FKey& Key, const TCHAR* Label, bool bLocked = false)
			{
				FTerControllerBindingEntry Binding;
				Binding.Key = Key; Binding.Label = FText::FromString(Label); Binding.bLocked = bLocked;
				Binding.MappingName = FName(Label);
				return Binding;
			};
			Diagram->SetBindings({Entry(EKeys::Gamepad_LeftThumbstick, TEXT("이동"), true), Entry(EKeys::Gamepad_RightThumbstick, TEXT("카메라"), true),
				Entry(EKeys::Gamepad_LeftShoulder, TEXT("가드")), Entry(EKeys::Gamepad_RightShoulder, TEXT("걷기")),
				Entry(EKeys::Gamepad_RightTrigger, TEXT("상호작용")), Entry(EKeys::Gamepad_FaceButton_Bottom, TEXT("점프")),
				Entry(EKeys::Gamepad_FaceButton_Right, TEXT("달리기")), Entry(EKeys::Gamepad_FaceButton_Left, TEXT("무기 1")),
				Entry(EKeys::Gamepad_FaceButton_Top, TEXT("무기 2")), Entry(EKeys::Gamepad_Special_Left, TEXT("스캔")),
				Entry(EKeys::Gamepad_DPad_Up, TEXT("퀵 슬롯 1")), Entry(EKeys::Gamepad_DPad_Down, TEXT("퀵 슬롯 2")),
				Entry(EKeys::Gamepad_RightThumbstick, TEXT("락온"))});
			for (const TPair<ETerControllerLayout, const TCHAR*>& Layout : TArray<TPair<ETerControllerLayout, const TCHAR*>>{
				{ETerControllerLayout::Xbox, TEXT("Diagram_Xbox.png")}, {ETerControllerLayout::PlayStation, TEXT("Diagram_PlayStation.png")}})
			{
				Diagram->SetControllerLayout(Layout.Key);
				TestTrue(FString::Printf(TEXT("%s written"), Layout.Value), SaveWidgetPreview(DiagramSlate, FVector2D(880.0, 440.0), Folder / Layout.Value));
			}
		}

		// Loading screen (the reason text only exists outside Shipping/Test).
		if (UClass* LoadingClass = LoadClass<UTerLoadingScreenWidget>(nullptr, TEXT("/Game/Ter/UI/LoadingScreen/WBP_TerLoadingScreen.WBP_TerLoadingScreen_C")))
		{
			auto Loading = TStrongObjectPtr<UTerLoadingScreenWidget>(CreateWidget<UTerLoadingScreenWidget>(Instance.Get(), LoadingClass));
			const TSharedRef<SWidget> LoadingSlate = Loading->TakeWidget();
			if (UTextBlock* Reason = Cast<UTextBlock>(Loading->WidgetTree->FindWidget(TEXT("ReasonText"))))
			{
				Reason->SetText(FText::FromString(TEXT("World hasn't begun play")));
			}
			TestTrue(TEXT("Loading screen preview written"), SaveWidgetPreview(LoadingSlate, FVector2D(1920.0, 1080.0), Folder / TEXT("LoadingScreen.png")));
		}

		// Main menu has no backdrop of its own (a world scene will show behind it); a light grey stands in for it.
		if (UClass* MenuClass = LoadClass<UTerMainMenuWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/PauseMenu/WBP_MainMenu.WBP_MainMenu_C")))
		{
			auto Menu = TStrongObjectPtr<UTerMainMenuWidget>(CreateWidget<UTerMainMenuWidget>(Instance.Get(), MenuClass));
			const TSharedRef<SWidget> MenuSlate = SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.45f, 0.5f, 0.55f, 1.f))
				.Padding(0.f)
				[Menu->TakeWidget()];
			TestTrue(TEXT("Main menu preview written"), SaveWidgetPreview(MenuSlate, FVector2D(1920.0, 1080.0), Folder / TEXT("MainMenu.png")));
		}

		// Shared skins: a main panel frame holding buttons and rows in their idle, highlighted, selected and inverted states.
		{
			const UTerUIStyleSettings& Style = UTerUIStyleSettings::Get();
			UClass* FrameClass = Style.PanelFrameClass.LoadSynchronous();
			UClass* ButtonClass = Style.ButtonSkinClass.LoadSynchronous();
			UClass* RowClass = Style.RowSkinClass.LoadSynchronous();
			if (TestNotNull(TEXT("Panel frame class"), FrameClass) && TestNotNull(TEXT("Button skin class"), ButtonClass) && TestNotNull(TEXT("Row skin class"), RowClass))
			{
				auto Frame = TStrongObjectPtr<UTerUIPanelFrame>(CreateWidget<UTerUIPanelFrame>(Instance.Get(), FrameClass));
				Frame->HeaderTitle = FText::FromString(TEXT("SYSTEM CONFIG"));
				UVerticalBox* List = NewObject<UVerticalBox>(Frame.Get());
				TArray<TStrongObjectPtr<UTerUISkinWidget>> Skins;
				const auto AddButton = [&](const TCHAR* Label, UTerUISkinStyle* SkinStyle, float Highlight, bool bSelected)
				{
					UTerUIButtonSkin* Skin = CreateWidget<UTerUIButtonSkin>(Instance.Get(), ButtonClass);
					Skin->SetStyle(SkinStyle);
					Skin->SetLabelText(FText::FromString(Label));
					List->AddChildToVerticalBox(Skin)->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
					Skins.Add(TStrongObjectPtr<UTerUISkinWidget>(Skin));
					return [Skin, Highlight, bSelected]() { Skin->SetSelected(bSelected); Skin->SetHighlightAlpha(Highlight); Skin->SetBracketOffset(Highlight > 0.f ? 0.f : 6.f); };
				};
				const auto AddRow = [&](const TCHAR* Label, float Highlight)
				{
					UTerUIRowSkin* Row = CreateWidget<UTerUIRowSkin>(Instance.Get(), RowClass);
					UHorizontalBox* Content = NewObject<UHorizontalBox>(Row);
					UTextBlock* Text = NewObject<UTextBlock>(Content);
					Text->SetText(FText::FromString(Label));
					FSlateFontInfo Font = Text->GetFont(); Font.Size = 20; Text->SetFont(Font);
					Content->AddChildToHorizontalBox(Text)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
					UTextBlock* Value = NewObject<UTextBlock>(Content);
					Value->SetText(FText::FromString(TEXT("< HIGH >")));
					Value->SetFont(Font);
					Content->AddChildToHorizontalBox(Value);
					// Checked toggle: the row styles it (frame + mark) and inverts it with the row.
					UCheckBox* Toggle = NewObject<UCheckBox>(Content);
					Toggle->SetIsChecked(true);
					Content->AddChildToHorizontalBox(Toggle)->SetPadding(FMargin(24.f, 0.f, 0.f, 0.f));
					Row->SetRowContent(Content);
					List->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
					Skins.Add(TStrongObjectPtr<UTerUISkinWidget>(Row));
					return [Row, Highlight]() { Row->SetHighlightAlpha(Highlight); Row->SetBracketOffset(Highlight > 0.f ? 0.f : 6.f); };
				};
				TArray<TFunction<void()>> States;
				States.Add(AddButton(TEXT("Category (idle)"), Style.CategoryTabStyle.LoadSynchronous(), 0.f, false));
				States.Add(AddButton(TEXT("Category (selected)"), Style.CategoryTabStyle.LoadSynchronous(), 0.f, true));
				States.Add(AddButton(TEXT("Category (focused)"), Style.CategoryTabStyle.LoadSynchronous(), 1.f, true));
				States.Add(AddButton(TEXT("Action (idle)"), Style.ActionStyle.LoadSynchronous(), 0.f, false));
				States.Add(AddButton(TEXT("Action (hover)"), Style.ActionStyle.LoadSynchronous(), 1.f, false));
				States.Add(AddRow(TEXT("Option row (idle)"), 0.f));
				States.Add(AddRow(TEXT("Option row (focused, inverted)"), 1.f));
				Frame->SetContentForSlot(TEXT("Slot_PanelContent"), List);
				const TSharedRef<SWidget> FrameSlate = SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.2f, 0.24f, 0.28f, 1.f))
					.Padding(FMargin(160.f, 80.f))
					[Frame->TakeWidget()];
				// Construction resets the skins, so the states are set after the first draw.
				SaveWidgetPreview(FrameSlate, FVector2D(1280.0, 900.0), Folder / TEXT("Components.png"));
				for (const TFunction<void()>& State : States) { State(); }
				TestTrue(TEXT("Components preview written"), SaveWidgetPreview(FrameSlate, FVector2D(1280.0, 900.0), Folder / TEXT("Components.png")));
			}
		}

		// Pause, system menu and save slots over a light grey that stands in for the game view.
		const auto OverGame = [](const TSharedRef<SWidget>& Content) -> TSharedRef<SWidget>
		{
			return SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.45f, 0.5f, 0.55f, 1.f))
				.Padding(0.f)
				[Content];
		};
		if (UClass* PauseClass = LoadClass<UTerPauseMenuWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/PauseMenu/WBP_PauseMenu.WBP_PauseMenu_C")))
		{
			auto Pause = TStrongObjectPtr<UTerPauseMenuWidget>(CreateWidget<UTerPauseMenuWidget>(Instance.Get(), PauseClass));
			TestTrue(TEXT("Pause menu preview written"), SaveWidgetPreview(OverGame(Pause->TakeWidget()), FVector2D(1920.0, 1080.0), Folder / TEXT("PauseMenu.png")));
		}
		if (UClass* SystemClass = LoadClass<UTerSystemMenuWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/PauseMenu/WBP_SystemMenu.WBP_SystemMenu_C")))
		{
			auto System = TStrongObjectPtr<UTerSystemMenuWidget>(CreateWidget<UTerSystemMenuWidget>(Instance.Get(), SystemClass));
			TestTrue(TEXT("System menu preview written"), SaveWidgetPreview(OverGame(System->TakeWidget()), FVector2D(1920.0, 1080.0), Folder / TEXT("SystemMenu.png")));
		}
		if (UClass* SlotsClass = LoadClass<UTerSaveSlotPopupWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/PauseMenu/WBP_SaveSlotPopup.WBP_SaveSlotPopup_C")))
		{
			// NativeConstruct lists the save-mode slots; SetupSlots would also focus one, which needs a player.
			auto Slots = TStrongObjectPtr<UTerSaveSlotPopupWidget>(CreateWidget<UTerSaveSlotPopupWidget>(Instance.Get(), SlotsClass));
			const TSharedRef<SWidget> SlotsSlate = OverGame(Slots->TakeWidget());
			TestTrue(TEXT("Save slot preview written"), SaveWidgetPreview(SlotsSlate, FVector2D(1920.0, 1080.0), Folder / TEXT("SaveSlots.png")));
		}

		// Shared confirmation dialog.
		if (UClass* DialogClass = LoadClass<UTerConfirmDialogWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/PauseMenu/WBP_ConfirmDialog.WBP_ConfirmDialog_C")))
		{
			auto Dialog = TStrongObjectPtr<UTerConfirmDialogWidget>(CreateWidget<UTerConfirmDialogWidget>(Instance.Get(), DialogClass));
			FTerUIDialogDescriptor Descriptor;
			Descriptor.Header = FText::FromString(TEXT("전체 초기화"));
			Descriptor.Body = FText::FromString(TEXT("모든 설정과 키 설정을 기본값으로 되돌립니다. 계속할까요?"));
			Descriptor.ConfirmText = FText::FromString(TEXT("초기화"));
			Descriptor.CancelText = FText::FromString(TEXT("취소"));
			Dialog->SetupDialog(Descriptor);
			TestTrue(TEXT("Dialog preview written"), SaveWidgetPreview(Dialog->TakeWidget(), FVector2D(1920.0, 1080.0), Folder / TEXT("ConfirmDialog.png")));
		}

		// Options screen on the keyboard key list with the rebind prompt open.
		if (UClass* SettingsClass = LoadClass<UTerSettingsWidget>(nullptr, TEXT("/Game/Ter/UI/FrontEnd/PauseMenu/WBP_Options.WBP_Options_C")))
		{
			auto Panel = TStrongObjectPtr<UTerSettingsWidget>(CreateWidget<UTerSettingsWidget>(Instance.Get(), SettingsClass));
			const TSharedRef<SWidget> PanelSlate = Panel->TakeWidget(); Panel->ActivateWidget();
			// Screen category with one row highlighted (inverted) to check the row and gauge skins.
			Panel->SelectTab(TEXT("Screen"));
			SaveWidgetPreview(PanelSlate, FVector2D(1920.0, 1080.0), Folder / TEXT("Options_Screen.png"));
			if (UTerUIRowSkin* Row = Cast<UTerUIRowSkin>(Panel->WidgetTree->FindWidget(TEXT("BrightnessFrame")))) { Row->SetHighlightAlpha(1.f); Row->SetBracketOffset(0.f); }
			if (UTerUIButtonSkin* Tab = Cast<UTerUIButtonSkin>(Panel->WidgetTree->FindWidget(TEXT("TabCameraSkin")))) { Tab->SetHighlightAlpha(1.f); Tab->SetBracketOffset(0.f); }
			TestTrue(TEXT("Options screen preview written"), SaveWidgetPreview(PanelSlate, FVector2D(1920.0, 1080.0), Folder / TEXT("Options_Screen.png")));
			Panel->SelectTab(TEXT("Controls"));
			TestTrue(TEXT("Options preview written"), SaveWidgetPreview(PanelSlate, FVector2D(1920.0, 1080.0), Folder / TEXT("Options_Controls.png")));
			if (UWidget* Modal = Panel->WidgetTree->FindWidget(TEXT("RebindModal"))) { Modal->SetVisibility(ESlateVisibility::Visible); }
			if (UTextBlock* Prompt = Cast<UTextBlock>(Panel->WidgetTree->FindWidget(TEXT("RebindModalPrompt")))) { Prompt->SetText(FText::FromString(TEXT("키를 누르세요"))); }
			TestTrue(TEXT("Rebind preview written"), SaveWidgetPreview(PanelSlate, FVector2D(1920.0, 1080.0), Folder / TEXT("Options_Rebind.png")));
			Panel->CloseSettings();
		}
	}
	IFileManager::Get().Delete(*TestIni);
	UWorld* World = Instance->GetWorld(); Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
	return true;
}

#endif
