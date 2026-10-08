#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITORONLY_DATA

#include "Tests/TerDialoguePresentationTestTypes.h"
#include "Tests/TerDialogueActionTestHandler.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueSpeakerDataAsset.h"
#include "Dialogue/TerDialogueCheatExtension.h"
#include "UI/Dialogue/TerDialogueLetterBoxWidget.h"
#include "UI/TerUIPolicy.h"
#include "UObject/UnrealType.h"
#include "UI/TerUIRootLayout.h"
#include "UI/TerUIManagerSettings.h"
#include "UI/TerUITagList.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameModes/TerGameFeatureAction_ActivateTerUI.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/SWidget.h"
#include "Input/Events.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/StringTableRegistry.h"
#include "Misc/AutomationTest.h"
#include "NKMLocalizationSettings.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	// Entirely transient: no authored files/assets or project configuration are saved.
	struct FPresentationFixture
	{
		FName TableId = FName(*(TEXT("/Game/__TerDialoguePresentation_") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT("/ST_Test.ST_Test")));
		TStrongObjectPtr<UGameInstance> Instance;
		TStrongObjectPtr<UStringTable> Table;
		TStrongObjectPtr<UTerDialogueSpeakerDataAsset> Speaker;
		TStrongObjectPtr<UTerDialogueScriptDataAsset> Script;
		TStrongObjectPtr<UTerDialogueContext> Context;
		TStrongObjectPtr<UTerDialogueRunner> Runner;
		TStrongObjectPtr<UTerDialoguePresentationController> Controller;
		TStrongObjectPtr<UTerDialoguePresentationTestEvents> Events;
		FText Error;
		FPresentationFixture()
		{
			Instance.Reset(NewObject<UGameInstance>(GEngine));
			TGuardValue<FString> RootGuard(GetMutableDefault<UNKMLocalizationSettings>()->StringTableAssetRoot.Path, TEXT("/Game/__TerDialogueAutomationEmpty"));
			TGuardValue<TArray<FNKMTextBindingProfile>> ProfilesGuard(GetMutableDefault<UNKMLocalizationSettings>()->TextBindingProfiles, {});
			TGuardValue<TArray<FNKMStringTableAliasOverride>> AliasesGuard(GetMutableDefault<UNKMLocalizationSettings>()->TableAliasOverrides, {});
			Instance->InitializeStandalone();
			Table.Reset(NewObject<UStringTable>());
			Table->GetMutableStringTable()->SetNamespace(TEXT("Ter.PresentationTest"));
			SetText(TEXT("Hello"));
			Table->GetMutableStringTable()->SetSourceString(TEXT("Choice"), TEXT("Next"), FString());
			FStringTableRegistry::Get().RegisterStringTable(TableId, Table->GetMutableStringTable());
			Speaker.Reset(NewObject<UTerDialogueSpeakerDataAsset>()); Speaker->SpeakerId = TEXT("Guide");
			Script.Reset(NewObject<UTerDialogueScriptDataAsset>());
			Script->DialogueId = TEXT("PresentationTest"); Script->EntryNodeId = TEXT("Entry"); Script->SpeakerAssets.Add(Speaker.Get());
			Script->Presentation.StyleTag = TerDialogueTags::Action_Request;
			auto Entry = Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Line"));
			auto Line = Flow(TEXT("Line"), ETerDialogueNodeType::Line, TEXT("Choice"));
			Line.SpeakerId = TEXT("Guide"); Line.TextId = TEXT("Line.Text"); Line.ContentText = FNKMTextRef(TableId, TEXT("Line"));
			auto Choice = Flow(TEXT("Choice"), ETerDialogueNodeType::Choice);
			FTerDialogueChoice Option; Option.ChoiceId = TEXT("Loop"); Option.TextId = TEXT("Choice.Loop");
			Option.LabelText = FNKMTextRef(TableId, TEXT("Choice")); Option.TargetNodeId = TEXT("Line"); Choice.Choices.Add(Option);
			Option.ChoiceId = TEXT("End"); Option.TextId = TEXT("Choice.End"); Option.TargetNodeId = TEXT("End"); Choice.Choices.Add(Option);
			Script->Nodes = {Entry, Line, Choice, Flow(TEXT("End"), ETerDialogueNodeType::End)};
			Context.Reset(NewObject<UTerDialogueContext>(Instance.Get()));
			Runner.Reset(NewObject<UTerDialogueRunner>(Instance.Get()));
			Controller.Reset(NewObject<UTerDialoguePresentationController>(Instance.Get()));
			Events.Reset(NewObject<UTerDialoguePresentationTestEvents>());
			Events->Runner = Runner.Get(); Events->Context = Context.Get(); Events->RestartScript = Script.Get();
			Controller->OnPresentationChanged.AddDynamic(Events.Get(), &UTerDialoguePresentationTestEvents::Changed);
			Controller->OnVoiceFailed.AddDynamic(Events.Get(), &UTerDialoguePresentationTestEvents::VoiceFailed);
			Runner->OnDialogueFailed.AddDynamic(Events.Get(), &UTerDialoguePresentationTestEvents::Failed);
		}
		FTerDialogueNodeData Flow(FName Id, ETerDialogueNodeType Type, FName Next = NAME_None)
		{ FTerDialogueNodeData Node; Node.NodeId = Id; Node.Type = Type; Node.NextNodeId = Next; return Node; }
		void SetText(const FString& Text) { Table->GetMutableStringTable()->SetSourceString(TEXT("Line"), Text, FString()); }
		bool Start(float Rate = 10, bool bVoice = false)
		{
			FTerDialoguePresentationOptions Options; Options.GraphemesPerSecond = Rate; Options.bPlayVoice = bVoice;
			if (!Controller->BindRunner(Runner.Get(), Options, Error)) { return false; }
			const bool bStarted = Runner->StartDialogue(Script.Get(), Context.Get());
			Error = Events->LastError;
			return bStarted;
		}
		void Tick(float Seconds) { ++GFrameCounter; Instance->GetWorld()->GetTimerManager().Tick(Seconds); }
		~FPresentationFixture()
		{
			Controller->OnPresentationChanged.Clear(); Controller->Detach(); Runner->StopDialogue();
			FStringTableRegistry::Get().UnregisterStringTable(TableId);
			UWorld* World = Instance->GetWorld(); Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPresentationInput, "Ter.Dialogue.Presentation.ManualInputAndStaleTokens", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPresentationInput::RunTest(const FString& Parameters)
{
	FPresentationFixture F;
	if (!TestTrue(TEXT("Start with controller"), F.Start())) { return false; }
	const FGuid First = F.Controller->GetPresentation().PresentationId;
	TestTrue(TEXT("Display has GUID"), First.IsValid());
	TestEqual(TEXT("Root dialogue identity"), F.Controller->GetPresentation().Line.DialogueId, F.Script->DialogueId);
	TestEqual(TEXT("Root style exposed"), F.Controller->GetPresentation().Line.Presentation.StyleTag, F.Script->Presentation.StyleTag);
	TestTrue(TEXT("Initially typing"), !F.Controller->GetPresentation().bTextFullyRevealed);
	TestTrue(TEXT("First click reveals"), F.Controller->RequestAdvance(First));
	TestEqual(TEXT("First click does not advance"), F.Runner->GetCurrentLine().PresentationId, First);
	TestEqual(TEXT("Full text"), F.Controller->GetPresentation().VisibleText.ToString(), FString(TEXT("Hello")));
	TestTrue(TEXT("Second click advances"), F.Controller->RequestAdvance(First));
	const FGuid Choice = F.Controller->GetPresentation().PresentationId;
	TestFalse(TEXT("Invalid choice rejected"), F.Controller->ChooseChoice(Choice, TEXT("Missing")));
	TestTrue(TEXT("Loop selected"), F.Controller->ChooseChoice(Choice, TEXT("Loop")));
	const FGuid Second = F.Controller->GetPresentation().PresentationId;
	TestTrue(TEXT("Same node has new identity"), First != Second);
	TestFalse(TEXT("Old line input rejected"), F.Controller->RequestAdvance(First));
	TestFalse(TEXT("Old choice input rejected"), F.Controller->ChooseChoice(Choice, TEXT("End")));
	F.Controller->RequestAdvance(Second); F.Controller->RequestAdvance(Second);
	TestTrue(TEXT("End selected"), F.Controller->ChooseChoice(F.Controller->GetPresentation().PresentationId, TEXT("End")));
	TestEqual(TEXT("Completed clears presentation"), F.Controller->GetPresentation().Phase, ETerDialoguePresentationPhase::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPresentationTyping, "Ter.Dialogue.Presentation.UnicodeTimingAndRichText", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPresentationTyping::RunTest(const FString& Parameters)
{
	FPresentationFixture F;
	const FString First(TEXT("e\u0301"));
	const FString Emoji(TEXT("\U0001F469\u200D\U0001F4BB"));
	F.SetText(First + Emoji + TEXT("Z"));
	if (!TestTrue(TEXT("Unicode line starts"), F.Start(1))) { return false; }
	F.Tick(0); F.Tick(1.1f);
	TestEqual(TEXT("Combining accent remains intact"), F.Controller->GetPresentation().VisibleText.ToString(), First);
	TestEqual(TEXT("Three graphemes, not UTF-16 units"), F.Controller->GetPresentation().TotalGraphemes, 3);
	F.Tick(1.0f);
	TestEqual(TEXT("Joined emoji remains intact"), F.Controller->GetPresentation().VisibleText.ToString(), First + Emoji);
	F.Tick(2.0f);
	TestTrue(TEXT("Hitch finishes typing"), F.Controller->GetPresentation().bTextFullyRevealed);
	TestTrue(TEXT("Final localized FText retained"), F.Controller->GetPresentation().VisibleText.IdenticalTo(F.Runner->GetCurrentLine().Content));
	F.Runner->StopDialogue();
	F.SetText(TEXT("<Bold>Hello</>"));
	FTerDialogueMetadataValue Format; Format.FieldId = TEXT("textFormat"); Format.NameValue = TEXT("RichText");
	F.Script->Nodes[1].PresentationData = {Format};
	TestTrue(TEXT("RichText starts"), F.Start(1));
	TestTrue(TEXT("RichText never exposes partial markup"), F.Controller->GetPresentation().bTextFullyRevealed);
	TestEqual(TEXT("Metadata exposed"), F.Controller->GetPresentation().Line.PresentationData[0].NameValue, FName(TEXT("RichText")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPresentationLifecycle, "Ter.Dialogue.Presentation.TimedStopDetachAndReentrantRestart", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPresentationLifecycle::RunTest(const FString& Parameters)
{
	FPresentationFixture F;
	F.Script->Nodes[1].AdvancePolicy = ETerDialogueAdvancePolicy::Timed; F.Script->Nodes[1].MinimumDisplaySeconds = 2;
	if (!TestTrue(TEXT("Timed line starts"), F.Start(1))) { return false; }
	TestTrue(TEXT("Timed text fully visible"), F.Controller->GetPresentation().bTextFullyRevealed);
	TestFalse(TEXT("Timed click blocked"), F.Controller->RequestAdvance(F.Controller->GetPresentation().PresentationId));
	F.Tick(0); F.Tick(1);
	TestEqual(TEXT("Still timed line"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
	F.Tick(1.1f);
	TestEqual(TEXT("Runner owns deadline"), F.Controller->GetPresentation().Phase, ETerDialoguePresentationPhase::Choices);
	F.Runner->StopDialogue();
	TestEqual(TEXT("Stop clears UI"), F.Controller->GetPresentation().Phase, ETerDialoguePresentationPhase::None);
	F.Script->Nodes[1].AdvancePolicy = ETerDialogueAdvancePolicy::Manual;
	TestTrue(TEXT("Manual restart"), F.Start(1));
	F.Controller->Detach(); const int32 Changes = F.Events->Changes;
	F.Tick(10);
	TestEqual(TEXT("Detach cancels typing"), F.Events->Changes, Changes);
	TestEqual(TEXT("Detach does not stop runner"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
	FTerDialoguePresentationOptions Options; Options.GraphemesPerSecond = 0; Options.bPlayVoice = false;
	TestTrue(TEXT("Late bind synchronizes"), F.Controller->BindRunner(F.Runner.Get(), Options, F.Error));
	TestEqual(TEXT("Late bind ID"), F.Controller->GetPresentation().PresentationId, F.Runner->GetCurrentPresentationId());
	F.Events->bRestartOnClear = true;
	const FGuid Old = F.Controller->GetPresentation().PresentationId;
	TestFalse(TEXT("Outer advance superseded"), F.Controller->RequestAdvance(Old));
	TestTrue(TEXT("Restart callback ran"), F.Events->bRestarted);
	TestEqual(TEXT("New session is not overwritten"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
	TestTrue(TEXT("New session has new ID"), F.Runner->GetCurrentPresentationId() != Old);
	F.Events->bStopOnLine = true;
	F.Runner->StartDialogue(F.Script.Get(), F.Context.Get()); F.Tick(10);
	TestEqual(TEXT("Stop from UI event is respected"), F.Runner->GetState(), ETerDialogueRunnerState::Stopped);
	TestEqual(TEXT("No stale timer resurrects UI"), F.Controller->GetPresentation().Phase, ETerDialoguePresentationPhase::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPresentationVoiceWidget, "Ter.Dialogue.Presentation.OptionalVoiceAndWidgetSubscription", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPresentationVoiceWidget::RunTest(const FString& Parameters)
{
	FPresentationFixture F;
	// A resolved non-Sound tests the failure path without disk writes or device-dependent playback.
	F.Script->Nodes[1].VoiceAsset = FSoftObjectPath(F.Script.Get());
	if (!TestTrue(TEXT("Bad optional voice does not fail flow"), F.Start(0, true))) { return false; }
	TestEqual(TEXT("Voice failure reported"), F.Events->VoiceFailures, 1);
	TestEqual(TEXT("Line still active"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
	FTerDialoguePresentationOptions Bad; Bad.GraphemesPerSecond = -1;
	TestFalse(TEXT("Bad options rejected"), F.Controller->BindRunner(F.Runner.Get(), Bad, F.Error));
	TestEqual(TEXT("Invalid bind preserves old runner"), F.Controller->GetRunner(), F.Runner.Get());
	auto Widget = TStrongObjectPtr<UTerDialoguePresentationTestWidget>(NewObject<UTerDialoguePresentationTestWidget>(F.Instance.Get()));
	Widget->SetPresentationController(F.Controller.Get());
	TestFalse(TEXT("Before construction no subscription"), F.Controller->OnPresentationChanged.Contains(Widget.Get(), TEXT("HandlePresentationChanged")));
	Widget->ConstructForTest();
	TestTrue(TEXT("Construction subscribes"), F.Controller->OnPresentationChanged.Contains(Widget.Get(), TEXT("HandlePresentationChanged")));
	Widget->DestructForTest();
	TestFalse(TEXT("Destruction unsubscribes"), F.Controller->OnPresentationChanged.Contains(Widget.Get(), TEXT("HandlePresentationChanged")));
	TestFalse(TEXT("Destroyed widget cannot advance"), Widget->RequestAdvance(F.Runner->GetCurrentPresentationId()));
	TestEqual(TEXT("Widget does not detach shared controller"), F.Controller->GetRunner(), F.Runner.Get());
	Widget->ConstructForTest();
	F.Events->bStopOnLine = true;
	F.Runner->StartDialogue(F.Script.Get(), F.Context.Get());
	TestEqual(TEXT("Reentrant Stop cannot leave stale line in widget"), Widget->LastPhase, ETerDialoguePresentationPhase::None);
	Widget->SetPresentationController(nullptr); Widget->DestructForTest();
	TestFalse(TEXT("Explicit replacement unsubscribes"), F.Controller->OnPresentationChanged.Contains(Widget.Get(), TEXT("HandlePresentationChanged")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPresentationWorldValidation, "Ter.Dialogue.Presentation.WorldAndOptionsValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPresentationWorldValidation::RunTest(const FString& Parameters)
{
	auto Runner = TStrongObjectPtr<UTerDialogueRunner>(NewObject<UTerDialogueRunner>());
	auto Controller = TStrongObjectPtr<UTerDialoguePresentationController>(NewObject<UTerDialoguePresentationController>());
	FTerDialoguePresentationOptions Options; FText Error;
	TestFalse(TEXT("Typing/audio without World rejected"), Controller->BindRunner(Runner.Get(), Options, Error));
	Options.GraphemesPerSecond = 0; Options.bPlayVoice = false;
	TestTrue(TEXT("Instant silent presentation without World supported"), Controller->BindRunner(Runner.Get(), Options, Error));
	TestFalse(TEXT("Null runner rejected"), Controller->BindRunner(nullptr, Options, Error));
	TestEqual(TEXT("Rejected bind preserves prior runner"), Controller->GetRunner(), Runner.Get());
	Controller->Detach();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPresentationActionCleanup, "Ter.Dialogue.Presentation.ActionAndFailureRetireDisplay", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPresentationActionCleanup::RunTest(const FString& Parameters)
{
	FPresentationFixture F;
	auto Action = F.Flow(TEXT("Action"), ETerDialogueNodeType::Action, TEXT("Choice"));
	Action.ActionId = TEXT("Presentation.Test"); Action.ActionTimeoutSeconds = 10;
	F.Script->Nodes[1].NextNodeId = TEXT("Action"); F.Script->Nodes.Add(Action);
	auto Handler = TStrongObjectPtr<UTerDialogueActionTestHandler>(NewObject<UTerDialogueActionTestHandler>());
	F.Context->SetActionHandler(Handler.Get());
	if (!TestTrue(TEXT("Action script starts"), F.Start(1))) { return false; }
	const FGuid Old = F.Controller->GetPresentation().PresentationId;
	F.Controller->RequestAdvance(Old);
	TestTrue(TEXT("Advance into pending action"), F.Controller->RequestAdvance(Old));
	TestEqual(TEXT("Action retires line immediately"), F.Controller->GetPresentation().Phase, ETerDialoguePresentationPhase::None);
	TestFalse(TEXT("Action cannot be bypassed by stale click"), F.Controller->RequestAdvance(Old));
	TestFalse(TEXT("Action failure reported"), F.Runner->CompleteAction(Handler->LastRequest, false, FText::FromString(TEXT("Expected action failure"))));
	TestEqual(TEXT("Action failure state"), F.Runner->GetState(), ETerDialogueRunnerState::Failed);
	TestEqual(TEXT("Failure keeps UI cleared"), F.Controller->GetPresentation().Phase, ETerDialoguePresentationPhase::None);
	F.Tick(20);
	TestEqual(TEXT("Cancelled typing does not update failed session"), F.Controller->GetPresentation().Phase, ETerDialoguePresentationPhase::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLetterBoxBinding, "Ter.Dialogue.LetterBox.AssetBindingAndInput", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerLetterBoxBinding::RunTest(const FString& Parameters)
{
	FPresentationFixture F;
	UClass* Class = LoadClass<UTerDialogueLetterBoxWidget>(nullptr, TEXT("/Game/Ter/UI/WBP_LetterBox.WBP_LetterBox_C"));
	if (!TestNotNull(TEXT("Actual WBP_LetterBox loads with native parent"), Class)) { return false; }
	auto Widget = TStrongObjectPtr<UTerDialogueLetterBoxWidget>(CreateWidget<UTerDialogueLetterBoxWidget>(F.Instance.Get(), Class));
	if (!TestNotNull(TEXT("Actual LetterBox created"), Widget.Get())) { return false; }
	Widget->SetPresentationController(F.Controller.Get());
	auto SlateWidget = Widget->TakeWidget();
	auto* Text = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("DialogueText")));
	auto* Choices = Cast<UVerticalBox>(Widget->GetWidgetFromName(TEXT("DialogueChoices")));
	auto* SpeakerName = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("DialogueSpeakerName")));
	if (!TestNotNull(TEXT("Bound text"), Text) || !TestNotNull(TEXT("Bound choices"), Choices)
		|| !TestNotNull(TEXT("Bound speaker name"), SpeakerName)) { return false; }
	F.Table->GetMutableStringTable()->SetSourceString(TEXT("SpeakerName"), TEXT("Guide Name"), FString());
	F.Speaker->DisplayNameText = FNKMTextRef(F.TableId, TEXT("SpeakerName"));
	TestNull(TEXT("Next button removed from asset"), Widget->GetWidgetFromName(TEXT("DialogueAdvance")));
	TestNull(TEXT("Next label removed from asset"), Widget->GetWidgetFromName(TEXT("DialogueAdvanceLabel")));
	const FGeometry Geometry;
	auto Press = [&](FKey Key, bool bRepeat = false)
	{ return SlateWidget->OnPreviewKeyDown(Geometry, FKeyEvent(Key, FModifierKeysState(), uint32(0), bRepeat, 0, 0)).IsEventHandled(); };
	const FPointerEvent Click(0, FVector2D::ZeroVector, FVector2D::ZeroVector, TSet<FKey>{EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0, FModifierKeysState());
	TestTrue(TEXT("Start manual line"), F.Start(1));
	TestEqual(TEXT("Speaker uses localized display name"), SpeakerName->GetText().ToString(), FString(TEXT("Guide Name")));
	TestFalse(TEXT("Inactive widget does not consume key"), Press(EKeys::SpaceBar));
	Widget->ActivateWidget();
	TestTrue(TEXT("Widget accepts keyboard focus"), Widget->IsFocusable());
	TestFalse(TEXT("Escape is reserved for menus"), Press(EKeys::Escape));
	TestTrue(TEXT("Arbitrary keyboard press handled"), Press(EKeys::A));
	TestEqual(TEXT("First key reveals text"), Text->GetText().ToString(), FString(TEXT("Hello")));
	const FGuid FirstLine = F.Runner->GetCurrentPresentationId();
	TestTrue(TEXT("Held-key repeat is consumed"), Press(EKeys::A, true));
	TestEqual(TEXT("Repeat does not advance line"), F.Runner->GetCurrentPresentationId(), FirstLine);
	TestTrue(TEXT("Mouse click anywhere advances"), SlateWidget->OnMouseButtonDown(Geometry, Click).IsEventHandled());
	TestEqual(TEXT("Choice buttons generated"), Choices->GetChildrenCount(), 2);
	TestEqual(TEXT("Previous full line remains under choices"), Text->GetText().ToString(), FString(TEXT("Hello")));
	TestEqual(TEXT("Choices keep the previous speaker"), SpeakerName->GetText().ToString(), FString(TEXT("Guide Name")));
	TestEqual(TEXT("Choice option label on actual button"), CastChecked<UTextBlock>(CastChecked<UButton>(Choices->GetChildAt(0))->GetContent())->GetText().ToString(), FString(TEXT("Next")));
	TestFalse(TEXT("Any-key input leaves choice navigation alone"), Press(EKeys::Down));
	auto OldEndButton = TStrongObjectPtr<UButton>(Cast<UButton>(Choices->GetChildAt(1)));
	CastChecked<UButton>(Choices->GetChildAt(0))->OnClicked.Broadcast();
	const FGuid NewLine = F.Runner->GetCurrentPresentationId();
	OldEndButton->OnClicked.Broadcast();
	TestEqual(TEXT("Old choice button cannot end a new display"), F.Runner->GetCurrentPresentationId(), NewLine);
	Press(EKeys::A, true);
	TestTrue(TEXT("Repeat cannot reveal next line"), Text->GetText().IsEmpty());
	TestTrue(TEXT("Gamepad button reveals text"), Press(EKeys::Gamepad_FaceButton_Bottom));
	TestEqual(TEXT("Gamepad reveal text"), Text->GetText().ToString(), FString(TEXT("Hello")));
	F.Runner->StopDialogue();
	TestEqual(TEXT("Stop clears text"), Text->GetText().ToString(), FString());
	TestTrue(TEXT("Stop clears speaker"), SpeakerName->GetText().IsEmpty());
	TestEqual(TEXT("Empty speaker is collapsed"), SpeakerName->GetVisibility(), ESlateVisibility::Collapsed);
	F.Speaker->DisplayNameText = FNKMTextRef();
	F.Script->Nodes[1].AdvancePolicy = ETerDialogueAdvancePolicy::Timed;
	F.Script->Nodes[1].MinimumDisplaySeconds = 2;
	TestTrue(TEXT("Timed restart"), F.Start());
	TestEqual(TEXT("Missing display name falls back to speaker ID"), SpeakerName->GetText().ToString(), FString(TEXT("Guide")));
	Press(EKeys::SpaceBar);
	SlateWidget->OnMouseButtonDown(Geometry, Click);
	TestEqual(TEXT("Keys and mouse cannot skip timed line"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
	Widget->DeactivateWidget();
	Widget->SetPresentationController(nullptr);
	TestTrue(TEXT("Detach clears speaker"), SpeakerName->GetText().IsEmpty());
	TestFalse(TEXT("Detach unsubscribes widget"), F.Controller->OnPresentationChanged.Contains(Widget.Get(), TEXT("HandlePresentation")));
	TestEqual(TEXT("Detach does not stop shared runner"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
	TestFalse(TEXT("Detached widget does not consume key"), Press(EKeys::SpaceBar));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueCheatRegistration, "Ter.Dialogue.LetterBox.CheatAutoRegistration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueCheatRegistration::RunTest(const FString& Parameters)
{
	FPresentationFixture F;
	auto* Player = F.Instance->GetWorld()->SpawnActor<APlayerController>();
	if (!TestNotNull(TEXT("Test player"), Player)) { return false; }
	Player->AddCheats(true);
	if (!TestNotNull(TEXT("CheatManager"), Player->CheatManager.Get())) { return false; }
	TestNotNull(TEXT("Module attaches dialogue extension automatically"), Player->CheatManager->FindCheatManagerExtension<UTerDialogueCheatExtension>());
	TestTrue(TEXT("Status command routes through CheatManager"), Player->CheatManager->ProcessConsoleExec(TEXT("TerDialogueStatus"), *GLog, Player));
	TestTrue(TEXT("Stop command routes through CheatManager"), Player->CheatManager->ProcessConsoleExec(TEXT("TerDialogueStop"), *GLog, Player));
	Player->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLetterBoxLayerPipeline, "Ter.Dialogue.LetterBox.TerUILayerPipeline", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerLetterBoxLayerPipeline::RunTest(const FString& Parameters)
{
	FPresentationFixture F;
	UClass* PolicyClass = LoadClass<UTerUIPolicy>(nullptr, TEXT("/Game/Ter/UI/Tests/BP_TerUITestPolicy.BP_TerUITestPolicy_C"));
	UClass* RootClass = LoadClass<UTerUIRootLayout>(nullptr, TEXT("/Game/Ter/UI/WBP_TerUIRootLayout.WBP_TerUIRootLayout_C"));
	UClass* LetterBoxWidgetClass = LoadClass<UTerDialogueLetterBoxWidget>(nullptr, TEXT("/Game/Ter/UI/WBP_LetterBox.WBP_LetterBox_C"));
	if (!TestNotNull(TEXT("Migrated Ter Policy"), PolicyClass) || !TestNotNull(TEXT("Migrated Ter RootLayout"), RootClass)
		|| !TestNotNull(TEXT("LetterBox class"), LetterBoxWidgetClass)) { return false; }
	TestTrue(TEXT("No global test Policy leaks into external levels"), GetDefault<UTerUIManagerSettings>()->DefaultPolicyClass.ToSoftObjectPath() != FSoftObjectPath(PolicyClass));
	TestEqual(TEXT("Policy uses migrated RootLayout"), PolicyClass->GetDefaultObject<UTerUIPolicy>()->GetLayoutClass().Get(), RootClass);
	UClass* ExperienceClass = LoadClass<UTerExperienceDefinition>(nullptr, TEXT("/Game/Ter/Experiences/B_UITestExperience.B_UITestExperience_C"));
	if (!TestNotNull(TEXT("UI Test Experience"), ExperienceClass)) { return false; }
	TestTrue(TEXT("UI Test Experience activates Ter UI through its async Action"), ExperienceClass->GetDefaultObject<UTerExperienceDefinition>()->Actions.ContainsByPredicate(
		[](const UGameFeatureAction* Action) { return Action && Action->IsA<UTerGameFeatureAction_ActivateTerUI>(); }));
	for (const TCHAR* Path : {TEXT("/Game/Ter/UI/Hud/WBP_TerUIHUDScreen.WBP_TerUIHUDScreen_C"), TEXT("/Game/Ter/UI/FrontEnd/WBP_TerUIFrontEndScreen.WBP_TerUIFrontEndScreen_C")})
	{ TestNotNull(TEXT("Migrated extension host has Ter parent"), LoadClass<UTerUIActivatableWidget>(nullptr, Path)); }
	auto Root = TStrongObjectPtr<UTerUIRootLayout>(CreateWidget<UTerUIRootLayout>(F.Instance.Get(), RootClass));
	if (!TestNotNull(TEXT("Root created"), Root.Get())) { return false; }
	auto RootSlate = Root->TakeWidget();
	TestNotNull(TEXT("HUD layer bound"), Root->GetLayerWidget(UITags::UI_Layer_HUD));
	TestNotNull(TEXT("Modal layer bound"), Root->GetLayerWidget(UITags::UI_Layer_Modal));
	auto* Layer = Root->GetLayerWidget(UITags::UI_Layer_Menu);
	if (!TestNotNull(TEXT("Menu layer bound"), Layer)) { return false; }
	auto* LetterBox = Layer->AddWidget<UTerDialogueLetterBoxWidget>(LetterBoxWidgetClass);
	if (!TestNotNull(TEXT("LetterBox pushed into Menu stack"), LetterBox)) { return false; }
	TestTrue(TEXT("Layer owns LetterBox"), Layer->GetWidgetList().Contains(LetterBox));
	LetterBox->SetPresentationController(F.Controller.Get());
	TestTrue(TEXT("Presentation runs through stack"), F.Start(0));
	TestEqual(TEXT("Stack LetterBox receives line text"), CastChecked<UTextBlock>(LetterBox->GetWidgetFromName(TEXT("DialogueText")))->GetText().ToString(), FString(TEXT("Hello")));
	F.Runner->StopDialogue(); LetterBox->SetPresentationController(nullptr);
	Layer->RemoveWidget(*LetterBox);
	TestFalse(TEXT("Removal releases only dialogue widget"), Layer->GetWidgetList().Contains(LetterBox));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLetterBoxActionBranches, "Ter.Dialogue.LetterBox.ChoiceActionBranches", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerLetterBoxActionBranches::RunTest(const FString& Parameters)
{
	FPresentationFixture F;
	F.Table->GetMutableStringTable()->SetSourceString(TEXT("RightLabel"), TEXT("Right path"), FString());
	F.Script->Nodes[2].Choices[1].LabelText = FNKMTextRef(F.TableId, TEXT("RightLabel"));
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FString Route = Index == 0 ? TEXT("Left") : TEXT("Right");
		const FName ActionId(*(TEXT("Action.") + Route));
		const FName ResultId(*(TEXT("Result.") + Route));
		F.Script->Nodes[2].Choices[Index].TargetNodeId = ActionId;
		auto Action = F.Flow(ActionId, ETerDialogueNodeType::Action, ResultId);
		Action.ActionTag = TerDialogueTags::Action_Request; Action.ActionWaitPolicy = ETerDialogueActionWaitPolicy::WaitForCompletion;
		auto Result = F.Script->Nodes[1]; Result.NodeId = ResultId; Result.NextNodeId = TEXT("End");
		Result.TextId = FName(*(TEXT("Result.") + Route + TEXT(".Text")));
		const FString Key = Route + TEXT("Result");
		F.Table->GetMutableStringTable()->SetSourceString(Key, Route + TEXT(" action complete"), FString());
		Result.ContentText = FNKMTextRef(F.TableId, Key);
		F.Script->Nodes.Add(Action); F.Script->Nodes.Add(Result);
	}
	UClass* Class = LoadClass<UTerDialogueLetterBoxWidget>(nullptr, TEXT("/Game/Ter/UI/WBP_LetterBox.WBP_LetterBox_C"));
	if (!TestNotNull(TEXT("LetterBox class"), Class)) { return false; }
	auto Widget = TStrongObjectPtr<UTerDialogueLetterBoxWidget>(CreateWidget<UTerDialogueLetterBoxWidget>(F.Instance.Get(), Class));
	Widget->SetPresentationController(F.Controller.Get()); auto SlateWidget = Widget->TakeWidget();
	auto* Text = CastChecked<UTextBlock>(Widget->GetWidgetFromName(TEXT("DialogueText")));
	auto* Choices = CastChecked<UVerticalBox>(Widget->GetWidgetFromName(TEXT("DialogueChoices")));
	TestEqual(TEXT("Choices live outside Lower in their own area"), Choices->GetParent()->GetParent()->GetName(), FString(TEXT("ChoiceArea")));
	FGuid RequestId; FName ActionNode;
	auto Listener = UGameplayMessageSubsystem::Get(F.Instance.Get()).RegisterListener<FTerDialogueActionRequest>(TerDialogueTags::Action_Request,
		[&](FGameplayTag, const FTerDialogueActionRequest& Request) { if (Request.Runner == F.Runner.Get()) { RequestId = Request.RequestId; ActionNode = Request.NodeId; } });
	for (int32 Index = 0; Index < 2; ++Index)
	{
		if (!TestTrue(TEXT("Start branch test"), F.Start(0))) { Listener.Unregister(); return false; }
		F.Controller->RequestAdvance(F.Runner->GetCurrentPresentationId());
		if (!TestEqual(TEXT("Both choice buttons exist"), Choices->GetChildrenCount(), 2)) { Listener.Unregister(); return false; }
		TestEqual(TEXT("Choice keeps prompt"), Text->GetText().ToString(), FString(TEXT("Hello")));
		TestEqual(TEXT("Right label is not left label"), CastChecked<UTextBlock>(CastChecked<UButton>(Choices->GetChildAt(1))->GetContent())->GetText().ToString(), FString(TEXT("Right path")));
		CastChecked<UButton>(Choices->GetChildAt(Index))->OnClicked.Broadcast();
		const FString Route = Index == 0 ? TEXT("Left") : TEXT("Right");
		TestEqual(TEXT("Selected route dispatched its Action"), ActionNode, FName(*(TEXT("Action.") + Route)));
		TestEqual(TEXT("Action waits instead of showing result early"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForAction);
		TestTrue(TEXT("Matching completion releases Action"), F.Runner->CompleteAction(RequestId, true, FText()));
		TestEqual(TEXT("Result text follows selected branch"), Text->GetText().ToString(), Route + TEXT(" action complete"));
		F.Runner->StopDialogue();
		TestTrue(TEXT("Stop clears retained prompt"), Text->GetText().IsEmpty());
	}
	Listener.Unregister(); Widget->SetPresentationController(nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerLetterBoxVisibility, "Ter.Dialogue.LetterBox.HideRestoreAndChoiceContext", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerLetterBoxVisibility::RunTest(const FString&)
{
	FPresentationFixture F;
	UClass* RootClass = LoadClass<UTerUIRootLayout>(nullptr, TEXT("/Game/Ter/UI/WBP_TerUIRootLayout.WBP_TerUIRootLayout_C"));
	UClass* WidgetClass = LoadClass<UTerDialogueLetterBoxWidget>(nullptr, TEXT("/Game/Ter/UI/WBP_LetterBox.WBP_LetterBox_C"));
	if (!RootClass || !WidgetClass) { AddError(TEXT("Authored UI classes unavailable")); return false; }
	UClass* PolicyClass = LoadClass<UTerUIPolicy>(nullptr, TEXT("/Game/Ter/UI/Tests/BP_TerUITestPolicy.BP_TerUITestPolicy_C"));
	if (!PolicyClass) { AddError(TEXT("Authored UI policy unavailable")); return false; }
	TStrongObjectPtr<UTerUIPolicy> Policy(NewObject<UTerUIPolicy>(F.Instance.Get(), PolicyClass));
	TStrongObjectPtr<UTerUIRootLayout> Root(CreateWidget<UTerUIRootLayout>(F.Instance.Get(), RootClass));
	// Attach only the transient test root; no local-player viewport or asset mutation is needed.
	auto* RootProperty = FindFProperty<FObjectPropertyBase>(UTerUIPolicy::StaticClass(), TEXT("RootLayoutInstance"));
	if (!RootProperty) { AddError(TEXT("UI policy root property unavailable")); return false; }
	RootProperty->SetObjectPropertyValue_InContainer(Policy.Get(), Root.Get());
	auto SlateRoot = Root->TakeWidget(); auto* Layer = Root->GetLayerWidget(UITags::UI_Layer_Menu);
	if (!TestNotNull(TEXT("Menu stack exists"), Layer)) { return false; }
	Layer->SetTransitionDuration(0.f);
	TStrongObjectPtr<UTerDialogueLetterBoxWidget> Widget;
	TStrongObjectPtr<UTerDialogueLetterBoxWidget> HiddenWidget;
	F.Runner->ApplyUIVisibility.BindLambda([&](bool bVisible, FText&)
	{
		if (!bVisible && Widget.IsValid())
		{
			HiddenWidget.Reset(Widget.Get()); Widget->SetVisibility(ESlateVisibility::Collapsed);
			Widget->SetPresentationController(nullptr); Layer->SetTransitionDuration(.4f);
			Policy->RemoveWidgetFromLayer(UITags::UI_Layer_Menu, Widget.Get(), true); Widget->DeactivateWidget(); Widget.Reset();
		}
		else if (bVisible && !Widget.IsValid())
		{
			const float Duration = Layer->GetTransitionDuration(); Layer->SetTransitionDuration(0.f);
			Widget.Reset(Cast<UTerDialogueLetterBoxWidget>(Policy->PushWidgetToLayer(UITags::UI_Layer_Menu, WidgetClass)));
			Layer->SetTransitionDuration(Duration);
			if (Widget.IsValid()) { Widget->SetPresentationController(F.Controller.Get()); }
			return Widget.IsValid();
		}
		return true;
	});
	auto Hide = F.Flow(TEXT("Hide"), ETerDialogueNodeType::SetUIVisibility, TEXT("Pause")); Hide.bUIVisible = false;
	auto Pause = F.Flow(TEXT("Pause"), ETerDialogueNodeType::Delay, TEXT("Show")); Pause.DelaySeconds = .2f;
	auto Show = F.Flow(TEXT("Show"), ETerDialogueNodeType::SetUIVisibility, TEXT("Choice")); Show.bUIVisible = true;
	F.Script->Nodes[1].NextNodeId = Hide.NodeId; F.Script->Nodes.Append({Hide, Pause, Show});
	if (!TestTrue(TEXT("Visibility graph starts"), F.Start(0))) { F.Runner->ApplyUIVisibility.Unbind(); return false; }
	const FGuid PreviousLine = F.Controller->GetPresentation().PresentationId;
	TestTrue(TEXT("Line advances into hidden delay"), F.Controller->RequestAdvance(PreviousLine));
	TestFalse(TEXT("Runner reports hidden UI"), F.Runner->IsUIVisible());
	TestFalse(TEXT("Hidden widget relinquishes activation/input"), HiddenWidget->IsActivated());
	TestEqual(TEXT("Dialogue removed from stack while hidden"), Layer->GetWidgetList().Num(), 0);
	TestEqual(TEXT("Instant hide preserves the layer's animation configuration"), Layer->GetTransitionDuration(), .4f);
	TestFalse(TEXT("Retired line token rejected"), F.Controller->RequestAdvance(PreviousLine));
	// Reuse the same runner/controller without rebinding while no presentation token is active.
	TStrongObjectPtr<UTerDialogueScriptDataAsset> Replacement(NewObject<UTerDialogueScriptDataAsset>());
	Replacement->DialogueId = TEXT("DirectChoice"); Replacement->EntryNodeId = TEXT("Entry");
	auto DirectChoice = F.Script->Nodes[2];
	for (auto& Choice : DirectChoice.Choices) { Choice.TargetNodeId = TEXT("End"); }
	Replacement->Nodes = {F.Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Choice")), DirectChoice, F.Flow(TEXT("End"), ETerDialogueNodeType::End)};
	F.Runner->StopDialogue();
	TestTrue(TEXT("Same runner starts directly at a new-session Choice"), F.Runner->StartDialogue(Replacement.Get(), F.Context.Get()));
	TestTrue(TEXT("New session never inherits retired line cache"), F.Controller->GetPresentation().Line.Content.IsEmpty());
	F.Controller->ChooseChoice(F.Controller->GetPresentation().PresentationId, TEXT("End"));
	TestTrue(TEXT("Original graph restarts after cache test"), F.Runner->StartDialogue(F.Script.Get(), F.Context.Get()));
	F.Controller->RequestAdvance(F.Controller->GetPresentation().PresentationId);
	F.Tick(.01f); F.Tick(.3f);
	if (TestTrue(TEXT("UI restored"), Widget.IsValid()))
	{
		TestTrue(TEXT("Runner reports visible UI"), F.Runner->IsUIVisible());
		TestEqual(TEXT("Restoration has one widget, no duplicates"), Layer->GetWidgetList().Num(), 1);
		TestTrue(TEXT("Restored stack widget is activated"), Widget->IsActivated());
		TestEqual(TEXT("Prior line survives hide and Choice restore"), CastChecked<UTextBlock>(Widget->GetWidgetFromName(TEXT("DialogueText")))->GetText().ToString(), FString(TEXT("Hello")));
		TestEqual(TEXT("Restored presentation is Choice"), F.Controller->GetPresentation().Phase, ETerDialoguePresentationPhase::Choices);
		TestTrue(TEXT("Restored Choice can complete"), F.Controller->ChooseChoice(F.Controller->GetPresentation().PresentationId, TEXT("End")));
		Widget->SetPresentationController(nullptr); Layer->RemoveWidget(*Widget);
	}
	F.Runner->ApplyUIVisibility.Unbind();
	return true;
}

#endif
