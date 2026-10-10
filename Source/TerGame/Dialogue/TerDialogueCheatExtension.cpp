#include "Dialogue/TerDialogueCheatExtension.h"
#include "UI/Tests/TerDialogueUITestActor.h"
#include "EngineUtils.h"

#include "Dialogue/TerDialoguePresentationController.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueSpeakerDataAsset.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/StringTableRegistry.h"
#include "UI/Dialogue/TerDialogueLetterBoxWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"
#include "Components/ActorComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Misc/PackageName.h"
#include "TerLogChannels.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialogueCheatExtension)

namespace
{
	const FSoftObjectPath LetterBoxClass(TEXT("/Game/Ter/UI/WBP_LetterBox.WBP_LetterBox_C"));
	const TCHAR* DefaultScript = TEXT("/Game/Ter/Localization/Dialogue/Scripts/Test/PDA_TerDialogue_NewDialogue.PDA_TerDialogue_NewDialogue");
}

void UTerDialogueCheatExtension::TerDialoguePlay(const FString& ScriptPath)
{
#if !UE_BUILD_SHIPPING
	APlayerController* Player = GetPlayerController();
	if (!IsValid(Player) || !Player->IsLocalController() || !Player->GetLocalPlayer())
	{ UE_LOG(LogTerDialogue, Warning, TEXT("DIALOGUE CHEAT: playback requires a local player.")); return; }
	FString Path = ScriptPath.IsEmpty() ? FString(DefaultScript) : ScriptPath.TrimStartAndEnd();
	if (!Path.StartsWith(TEXT("/")) && !Path.IsEmpty())
	{
		for (TActorIterator<ATerDialogueUITestActor> It(GetWorld()); It; ++It)
		{ Cleanup(); It->PlayTestDialogue(Path); return; }
		bool bValidName = true;
		for (const TCHAR C : Path) { bValidName &= FChar::IsAlnum(C) || C == TEXT('_'); }
		if (!bValidName)
		{ UE_LOG(LogTerDialogue, Warning, TEXT("Invalid Dialogue name.")); return; }
		Path = FString::Printf(TEXT("/Game/Ter/Localization/Dialogue/Scripts/Test/PDA_TerDialogue_%s.PDA_TerDialogue_%s"), *Path, *Path);
	}
	if (!Path.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(FPackageName::ObjectPathToPackageName(Path)))
	{ UE_LOG(LogTerDialogue, Warning, TEXT("DIALOGUE CHEAT: use a compiled /Game/... Dialogue asset, not source JSON: %s"), *Path); return; }
	if (!Path.Contains(TEXT("."))) { Path += TEXT(".") + FPackageName::GetShortName(Path); }
	Cleanup();
	auto* Policy = NewObject<UTerDialoguePlaybackPolicy>(this);
	Policy->WidgetClass = TSoftClassPtr<UTerDialogueLetterBoxWidget>(LetterBoxClass);
	Policy->LayerTag = UITags::UI_Layer_Menu;
	FTerDialoguePlayRequest Request;
	Request.Script = TSoftObjectPtr<UTerDialogueScriptDataAsset>(FSoftObjectPath(Path));
	Request.Policy = Policy; Request.Player = Player; Request.Owner = this;
	Request.TargetActor = Player->GetPawn() ? static_cast<AActor*>(Player->GetPawn()) : Player;
	Request.bCreateDefaultProviders = true;
	PlaybackSession = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->PlayDialogue(Request);
	if (!PlaybackSession) { UE_LOG(LogTerDialogue, Warning, TEXT("DIALOGUE CHEAT: playback request rejected.")); return; }
	PlaybackSession->OnStarted.AddDynamic(this, &ThisClass::HandlePlaybackStarted);
	PlaybackSession->OnFinished.AddDynamic(this, &ThisClass::HandlePlaybackFinished);
	UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: preparing request=%s script=%s"), *PlaybackSession->RequestId.ToString(), *Path);
#endif
}

void UTerDialogueCheatExtension::TerDialogueTestAll()
{
#if !UE_BUILD_SHIPPING
	Cleanup();
	for (TActorIterator<ATerDialogueUITestActor> It(GetWorld()); It; ++It) { It->StartTestDialogue(); return; }
	UE_LOG(LogTemp, Warning, TEXT("TerDialogueTestAll requires L_UITest and its DialogueUITestActor."));
#endif
}

void UTerDialogueCheatExtension::TerDialogueTestAllAuto()
{
#if !UE_BUILD_SHIPPING
	Cleanup();
	for (TActorIterator<ATerDialogueUITestActor> It(GetWorld()); It; ++It) { It->RunAutomatedTests(); return; }
	UE_LOG(LogTemp, Warning, TEXT("TerDialogueTestAllAuto requires L_UITest and its DialogueUITestActor."));
#endif
}

void UTerDialogueCheatExtension::TerDialogueTestExpandedAuto()
{
#if !UE_BUILD_SHIPPING
	Cleanup();
	for (TActorIterator<ATerDialogueUITestActor> It(GetWorld()); It; ++It) { It->RunExpandedTests(); return; }
	UE_LOG(LogTerDialogue, Warning, TEXT("TerDialogueTestExpandedAuto requires L_UITest."));
#endif
}

void UTerDialogueCheatExtension::TerDialogueTestChoices()
{
#if !UE_BUILD_SHIPPING
	auto* Player = GetPlayerController();
	if (!IsValid(Player) || !Player->GetLocalPlayer()) { return; }
	Cleanup(); bChoiceTest = true;
	UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: loading transient Choice / Action branch test."));
	LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(LetterBoxClass,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleLoaded, Generation));
	if (!LoadHandle.IsValid()) { Cleanup(); }
#endif
}

UTerDialogueScriptDataAsset* UTerDialogueCheatExtension::CreateChoiceTestScript()
{
	ChoiceTestTableId = FName(*(TEXT("/Game/__TerDialogueDebug/") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT("/ST_Choices.ST_Choices")));
	ChoiceTestTable = NewObject<UStringTable>(this);
	auto Table = ChoiceTestTable->GetMutableStringTable(); Table->SetNamespace(ChoiceTestTableId.ToString());
	const auto SetText = [&](const TCHAR* Key, const TCHAR* Value)
	{
#if WITH_EDITORONLY_DATA
		Table->SetSourceString(Key, Value, FString());
#else
		Table->SetSourceString(Key, Value);
#endif
	};
	SetText(TEXT("Prompt"), TEXT("어느 길로 갈까요?"));
	SetText(TEXT("Left"), TEXT("왼쪽 길로 간다"));
	SetText(TEXT("Right"), TEXT("오른쪽 길로 간다"));
	SetText(TEXT("LeftResult"), TEXT("왼쪽 길의 Action이 완료되었습니다. 왼쪽 분기의 대사입니다."));
	SetText(TEXT("RightResult"), TEXT("오른쪽 길의 Action이 완료되었습니다. 오른쪽 분기의 대사입니다."));
	FStringTableRegistry::Get().RegisterStringTable(ChoiceTestTableId, Table);
	auto* Script = NewObject<UTerDialogueScriptDataAsset>(this); Script->DialogueId = TEXT("LetterBoxChoiceTest"); Script->EntryNodeId = TEXT("Entry");
	auto* Speaker = NewObject<UTerDialogueSpeakerDataAsset>(Script); Speaker->SpeakerId = TEXT("Guide"); Script->SpeakerAssets.Add(Speaker);
	FTerDialogueNodeData Entry; Entry.NodeId = TEXT("Entry"); Entry.Type = ETerDialogueNodeType::Entry; Entry.NextNodeId = TEXT("Prompt");
	FTerDialogueNodeData Prompt; Prompt.NodeId = TEXT("Prompt"); Prompt.Type = ETerDialogueNodeType::Line;
	Prompt.SpeakerId = TEXT("Guide"); Prompt.TextId = TEXT("Prompt.Text"); Prompt.ContentText = FNKMTextRef(ChoiceTestTableId, TEXT("Prompt")); Prompt.NextNodeId = TEXT("Choice");
	FTerDialogueNodeData Choice; Choice.NodeId = TEXT("Choice"); Choice.Type = ETerDialogueNodeType::Choice;
	Script->Nodes = {Entry, Prompt};
	for (const FName Route : {FName(TEXT("Left")), FName(TEXT("Right"))})
	{
		const FString Name = Route.ToString();
		FTerDialogueChoice Option; Option.ChoiceId = Route; Option.TextId = FName(*(Name + TEXT(".Text")));
		Option.LabelText = FNKMTextRef(ChoiceTestTableId, Name); Option.TargetNodeId = FName(*(TEXT("Action.") + Name)); Choice.Choices.Add(Option);
		FTerDialogueNodeData Action; Action.NodeId = Option.TargetNodeId; Action.Type = ETerDialogueNodeType::Action;
		Action.ActionTag = TerDialogueTags::Action_Request; Action.ActionWaitPolicy = ETerDialogueActionWaitPolicy::WaitForCompletion;
		Action.NextNodeId = FName(*(TEXT("Result.") + Name));
		FTerDialogueNodeData Result = Prompt; Result.NodeId = Action.NextNodeId; Result.TextId = FName(*(Name + TEXT(".Result")));
		Result.ContentText = FNKMTextRef(ChoiceTestTableId, Name + TEXT("Result")); Result.NextNodeId = TEXT("End");
		Script->Nodes.Add(Action); Script->Nodes.Add(Result);
	}
	FTerDialogueNodeData End; End.NodeId = TEXT("End"); End.Type = ETerDialogueNodeType::End;
	Script->Nodes.Add(Choice); Script->Nodes.Add(End);
	return Script;
}

void UTerDialogueCheatExtension::CompleteChoiceTestAction(uint64 ExpectedGeneration, FGuid RequestId)
{
	if (Generation != ExpectedGeneration || !Runner || Runner->GetPendingActionRequestId() != RequestId) { return; }
	UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: test Action completed request=%s"), *RequestId.ToString());
	Runner->CompleteAction(RequestId, true, FText());
}

void UTerDialogueCheatExtension::HandleLoaded(const uint64 ExpectedGeneration)
{
	if (ExpectedGeneration != Generation) { return; }
	auto* Script = bChoiceTest ? CreateChoiceTestScript() : Cast<UTerDialogueScriptDataAsset>(PendingScript.ResolveObject());
	UClass* UIClass = Cast<UClass>(LetterBoxClass.ResolveObject());
	APlayerController* Player = GetPlayerController();
	if (!IsValid(Player) || !Player->GetLocalPlayer() || !Script || !UIClass || !UIClass->IsChildOf(UTerDialogueLetterBoxWidget::StaticClass()))
	{ UE_LOG(LogTerDialogue, Warning, TEXT("DIALOGUE CHEAT: failed to load script or WBP_LetterBox is not a TerDialogueLetterBoxWidget.")); Cleanup(); return; }
	auto* UIManager = Player->GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>();
	if (!UIManager || !UIManager->IsPolicyInitialized())
	{ HandleFailed(FText::FromString(TEXT("TerUI is not ready. Wait for an Experience with Activate Ter UI before playing dialogue."))); return; }
	Context = NewObject<UTerDialogueContext>(this); Context->SetTargetActor(Player->GetPawn() ? static_cast<AActor*>(Player->GetPawn()) : Player);
	for (const auto& Registration : GetDefault<UTerDialogueSettings>()->Providers)
	{
		if (bChoiceTest) { break; }
		UClass* Class = Registration.ProviderClass.Get();
		// Gameplay Actors/components need explicit game registration, never NewObject from a cheat.
		if (!Class || Class->HasAnyClassFlags(CLASS_Abstract) || Class->IsChildOf(AActor::StaticClass()) || Class->IsChildOf(UActorComponent::StaticClass()))
		{ UE_LOG(LogTerDialogue, Warning, TEXT("DIALOGUE CHEAT: provider %s cannot be instantiated as a local UObject."), *Registration.ProviderId.ToString()); continue; }
		if (!Context->RegisterProvider(Registration.ProviderId, NewObject<UObject>(Context, Class)))
		{ UE_LOG(LogTerDialogue, Warning, TEXT("DIALOGUE CHEAT: failed to register provider %s."), *Registration.ProviderId.ToString()); }
	}
	Runner = UTerDialogueRunner::CreateDialogueRunner(Player);
	if (bChoiceTest)
	{
		ChoiceTestListener = UGameplayMessageSubsystem::Get(this).RegisterListener<FTerDialogueActionRequest>(TerDialogueTags::Action_Request,
			[this](FGameplayTag, const FTerDialogueActionRequest& Request)
			{
				if (Request.Runner != Runner || !Request.bWaitForCompletion) { return; }
				UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: test Action executing node=%s request=%s (1 second)"), *Request.NodeId.ToString(), *Request.RequestId.ToString());
				GetWorld()->GetTimerManager().SetTimer(ChoiceTestActionTimer,
					FTimerDelegate::CreateUObject(this, &ThisClass::CompleteChoiceTestAction, Generation, Request.RequestId), 1.0f, false);
			});
	}
	Presentation = UTerDialoguePresentationController::CreatePresentationController(Player);
	Runner->OnLineReady.AddDynamic(this, &ThisClass::HandleLine);
	Runner->OnChoicesReady.AddDynamic(this, &ThisClass::HandleChoices);
	Runner->OnDialogueCompleted.AddDynamic(this, &ThisClass::HandleCompleted);
	Runner->OnDialogueFailed.AddDynamic(this, &ThisClass::HandleFailed);
	Presentation->OnVoiceFailed.AddDynamic(this, &ThisClass::HandleVoiceFailed);
	FText Error;
	if (!Presentation->BindRunner(Runner, FTerDialoguePresentationOptions(), Error)) { HandleFailed(Error); return; }
	PresentationUIManager = UIManager;
	Widget = Cast<UTerDialogueLetterBoxWidget>(UIManager->PushWidget(UITags::UI_Layer_Menu, UIClass));
	if (!Widget) { HandleFailed(FText::FromString(TEXT("Could not push WBP_LetterBox onto Ter.UI.Layer.Menu."))); return; }
	Widget->SetPresentationController(Presentation);
	LoadHandle.Reset();
	UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: started dialogue=%s script=%s"), *Script->DialogueId.ToString(), *Script->GetPathName());
	Runner->StartDialogue(Script, Context);
}

void UTerDialogueCheatExtension::Cleanup()
{
	++Generation;
	const bool bManaged = PlaybackSession != nullptr;
	if (PlaybackSession)
	{
		PlaybackSession->OnStarted.RemoveAll(this); PlaybackSession->OnFinished.RemoveAll(this);
		if (GetWorld())
		{ if (auto* Manager = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()) { Manager->StopDialogue(PlaybackSession->RequestId); } }
		PlaybackSession = nullptr;
	}
	ChoiceTestListener.Unregister();
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(ChoiceTestActionTimer); }
	if (LoadHandle.IsValid()) { LoadHandle->CancelHandle(); LoadHandle.Reset(); }
	if (Runner)
	{
		Runner->OnLineReady.RemoveDynamic(this, &ThisClass::HandleLine);
		Runner->OnChoicesReady.RemoveDynamic(this, &ThisClass::HandleChoices);
		Runner->OnDialogueCompleted.RemoveDynamic(this, &ThisClass::HandleCompleted);
		Runner->OnDialogueFailed.RemoveDynamic(this, &ThisClass::HandleFailed);
		if (!bManaged) { Runner->StopDialogue(); }
	}
	if (Presentation) { Presentation->OnVoiceFailed.RemoveDynamic(this, &ThisClass::HandleVoiceFailed); Presentation->Detach(); }
	if (Widget)
	{
		Widget->SetPresentationController(nullptr); Widget->DeactivateWidget();
		if (auto* UIManager = PresentationUIManager.Get()) { UIManager->RemoveWidget(UITags::UI_Layer_Menu, Widget); }
	}
	PresentationUIManager.Reset();
	Widget = nullptr; Presentation = nullptr; Runner = nullptr; Context = nullptr; PendingScript.Reset();
	if (!ChoiceTestTableId.IsNone()) { FStringTableRegistry::Get().UnregisterStringTable(ChoiceTestTableId); }
	ChoiceTestTable = nullptr; ChoiceTestTableId = NAME_None; bChoiceTest = false;
}

void UTerDialogueCheatExtension::TerDialogueStop()
{
	UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: stopped")); Cleanup();
	for (TActorIterator<ATerDialogueUITestActor> It(GetWorld()); It; ++It) { It->StopTestDialogue(); }
}
void UTerDialogueCheatExtension::TerDialogueNext()
{
	UTerDialoguePresentationController* Current = Presentation;
	const FGuid Id = Current ? Current->GetPresentation().PresentationId : FGuid();
	if (!Current || (!Current->RequestAdvance(Id) && Presentation == Current && Current->GetPresentation().PresentationId == Id))
	{ UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: Next rejected (not a manual line).")); }
}
void UTerDialogueCheatExtension::TerDialogueChoose(FName ChoiceId)
{
	UTerDialoguePresentationController* Current = Presentation;
	const FGuid Id = Current ? Current->GetPresentation().PresentationId : FGuid();
	if (!Current || (!Current->ChooseChoice(Id, ChoiceId) && Presentation == Current && Current->GetPresentation().PresentationId == Id))
	{ UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: choice '%s' rejected."), *ChoiceId.ToString()); }
}
void UTerDialogueCheatExtension::TerDialogueSkip()
{
	for (TActorIterator<ATerDialogueUITestActor> It(GetWorld()); It; ++It) { It->SkipTestDialogue(); return; }
	if (PlaybackSession) { PlaybackSession->RequestSkip(true); }
}
void UTerDialogueCheatExtension::TerDialogueQTEInput(bool bSuccess)
{
	for (TActorIterator<ATerDialogueUITestActor> It(GetWorld()); It; ++It) { It->SubmitQTEInput(bSuccess); return; }
}
void UTerDialogueCheatExtension::TerDialogueTestQTEAuto()
{ for (TActorIterator<ATerDialogueUITestActor> It(GetWorld()); It; ++It) { It->RunQTEResultTests(); return; } }
void UTerDialogueCheatExtension::TerDialogueStatus()
{
	if (PlaybackSession)
	{ UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: request=%s playback=%s"), *PlaybackSession->RequestId.ToString(), *UEnum::GetValueAsString(PlaybackSession->State)); }
	UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: loading=%s runner=%s presentation=%s"), LoadHandle.IsValid() ? TEXT("true") : TEXT("false"),
		Runner ? *UEnum::GetValueAsString(Runner->GetState()) : TEXT("None"),
		Presentation ? *Presentation->GetPresentation().PresentationId.ToString() : TEXT("None"));
}
void UTerDialogueCheatExtension::HandlePlaybackStarted()
{
	if (!PlaybackSession) { return; }
	Runner = PlaybackSession->Runner; Presentation = PlaybackSession->Presentation;
	Runner->OnLineReady.AddDynamic(this, &ThisClass::HandleLine);
	Runner->OnChoicesReady.AddDynamic(this, &ThisClass::HandleChoices);
	Presentation->OnVoiceFailed.AddDynamic(this, &ThisClass::HandleVoiceFailed);
	UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: prepared request=%s"), *PlaybackSession->RequestId.ToString());
}
void UTerDialogueCheatExtension::HandlePlaybackFinished(ETerDialoguePlaybackState State, FText Error)
{
	UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: playback=%s error=%s"), *UEnum::GetValueAsString(State), *Error.ToString());
	Cleanup();
}
void UTerDialogueCheatExtension::HandleLine(const FTerDialogueLineViewData& Line)
{
	UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: line dialogue=%s node=%s speaker=%s policy=%s text=%s"),
		*Line.DialogueId.ToString(), *Line.NodeId.ToString(), *Line.SpeakerId.ToString(), *UEnum::GetValueAsString(Line.AdvancePolicy), *Line.Content.ToString());
}
void UTerDialogueCheatExtension::HandleChoices(const FTerDialogueChoiceSetViewData& Choices)
{
	UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: choices dialogue=%s node=%s count=%d"), *Choices.DialogueId.ToString(), *Choices.NodeId.ToString(), Choices.Choices.Num());
	for (const auto& Choice : Choices.Choices) { UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: choice id=%s label=%s"), *Choice.ChoiceId.ToString(), *Choice.Label.ToString()); }
}
void UTerDialogueCheatExtension::HandleCompleted() { UE_LOG(LogTerDialogue, Log, TEXT("DIALOGUE CHEAT: completed")); Cleanup(); }
void UTerDialogueCheatExtension::HandleFailed(FText Error) { UE_LOG(LogTerDialogue, Warning, TEXT("DIALOGUE CHEAT: failed: %s"), *Error.ToString()); Cleanup(); }
void UTerDialogueCheatExtension::HandleVoiceFailed(FGuid PresentationId, FText Error)
{ UE_LOG(LogTerDialogue, Warning, TEXT("DIALOGUE CHEAT: optional voice failed [%s]: %s"), *PresentationId.ToString(), *Error.ToString()); }
void UTerDialogueCheatExtension::RemovedFromCheatManager_Implementation() { Cleanup(); Super::RemovedFromCheatManager_Implementation(); }
void UTerDialogueCheatExtension::BeginDestroy() { Cleanup(); Super::BeginDestroy(); }
