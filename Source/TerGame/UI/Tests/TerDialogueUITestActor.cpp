#include "UI/Tests/TerDialogueUITestActor.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialoguePresentationController.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "UI/Dialogue/TerDialogueLetterBoxWidget.h"
#include "UI/FrontEnd/TerMainMenuWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "GameFramework/GameStateBase.h"
#include "GameModes/TerExperienceManagerComponent.h"
#include "GameModes/TerExperienceDefinition.h"
#include "GameFeatureAction.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerDialogueUITest, Log, All);

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(CubeAction, "Ter.Dialogue.Test.Action.Cube");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(LightAction, "Ter.Dialogue.Test.Action.Light");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(CubePayloadAction, "Ter.Dialogue.Test.Action.CubePayload");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(LightPayloadAction, "Ter.Dialogue.Test.Action.LightPayload");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(RouteLeft, "Ter.Dialogue.Test.Route.Left");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(RouteRight, "Ter.Dialogue.Test.Route.Right");
}

ATerDialogueUITestActor::ATerDialogueUITestActor()
{
	PrimaryActorTick.bCanEverTick = true;
	MainDialogue = FSoftObjectPath(TEXT("/Game/Ter/Localization/Dialogue/Scripts/Test/PDA_TerDialogue_UITestAllNodes.PDA_TerDialogue_UITestAllNodes"));
	TimeoutDialogue = FSoftObjectPath(TEXT("/Game/Ter/Localization/Dialogue/Scripts/Test/PDA_TerDialogue_UITestTimeout.PDA_TerDialogue_UITestTimeout"));
	ResultDialogue = FSoftObjectPath(TEXT("/Game/Ter/Localization/Dialogue/Scripts/Test/PDA_TerDialogue_UITestResult.PDA_TerDialogue_UITestResult"));
	LetterBoxClass = FSoftObjectPath(TEXT("/Game/Ter/UI/WBP_LetterBox.WBP_LetterBox_C"));
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Cube = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Cube")); Cube->SetupAttachment(RootComponent);
	Floor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Floor")); Floor->SetupAttachment(RootComponent);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Cube->SetStaticMesh(Mesh.Object); Cube->SetRelativeLocation(FVector(0, 0, 150)); Cube->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Floor->SetStaticMesh(Mesh.Object); Floor->SetRelativeScale3D(FVector(12, 10, .1)); Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera")); Camera->SetupAttachment(RootComponent);
	Camera->SetRelativeLocation(FVector(-850, 0, 450)); Camera->SetRelativeRotation(FRotator(-18, 0, 0));
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light")); Light->SetupAttachment(RootComponent);
	Light->SetRelativeLocation(FVector(-180, -150, 500)); Light->SetIntensity(18000); Light->SetAttenuationRadius(2000);
}

void ATerDialogueUITestActor::BeginPlay()
{
	Super::BeginPlay();
#if !UE_BUILD_SHIPPING
	bCommandLineSmoke = FParse::Param(FCommandLine::Get(), TEXT("TerDialogueSmoke")) || FParse::Param(FCommandLine::Get(), TEXT("TerDialogueExpandedSmoke")) || FParse::Param(FCommandLine::Get(), TEXT("TerDialogueQTESmoke"));
	CommandLineSmokeStartedAt = FPlatformTime::Seconds();
#endif
	auto& Messages = UGameplayMessageSubsystem::Get(this);
	StartListener = Messages.RegisterListener<FGameplayTagContainer>(TerFrontEndTags::StartInCurrentLevel,
		[this](FGameplayTag, const FGameplayTagContainer&) { StartTestDialogue(); });
	ActionListener = Messages.RegisterListener<FTerDialogueActionRequest>(CubeAction, this, &ThisClass::ReceiveAction);
	LightListener = Messages.RegisterListener<FTerDialogueActionRequest>(LightAction, this, &ThisClass::ReceiveExpandedAction);
	CubePayloadListener = Messages.RegisterListener<FTerDialogueActionRequest>(CubePayloadAction, this, &ThisClass::ReceiveExpandedAction);
	LightPayloadListener = Messages.RegisterListener<FTerDialogueActionRequest>(LightPayloadAction, this, &ThisClass::ReceiveExpandedAction);
	const FGameplayTag QTE = FGameplayTag::RequestGameplayTag(TEXT("Ter.Dialogue.Test.Action.QTE"));
	const FGameplayTag SkippableCube = FGameplayTag::RequestGameplayTag(TEXT("Ter.Dialogue.Test.Action.SkippableCube"));
	QTEListener = Messages.RegisterListener<FTerDialogueActionRequest>(QTE, this, &ThisClass::ReceiveResultAction);
	SkippableCubeListener = Messages.RegisterListener<FTerDialogueActionRequest>(SkippableCube, this, &ThisClass::ReceiveResultAction);
	SkipListener = Messages.RegisterListener<FTerDialogueActionSkipRequest>(TerDialogueTags::Action_Skip_Request, this, &ThisClass::ReceiveSkipAction);
	FGameplayTagContainer Actions(CubeAction); Actions.AddTag(LightAction);
	Actions.AddTag(CubePayloadAction); Actions.AddTag(LightPayloadAction);
	Actions.AddTag(QTE); Actions.AddTag(SkippableCube);
	GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->RegisterReadyReceiver(this, this, Actions);
}

void ATerDialogueUITestActor::EndPlay(const EEndPlayReason::Type Reason)
{
	StartListener.Unregister(); ActionListener.Unregister(); LightListener.Unregister();
	CubePayloadListener.Unregister(); LightPayloadListener.Unregister();
	QTEListener.Unregister(); SkippableCubeListener.Unregister(); SkipListener.Unregister();
	if (auto* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()) { Playback->UnregisterReceiver(this); }
	GetWorld()->GetTimerManager().ClearAllTimersForObject(this);
	ClearSession();
	Super::EndPlay(Reason);
}

void ATerDialogueUITestActor::Check(bool bPassed, const FString& Description)
{
	if (bPassed) { ++ChecksPassed; } else { ++ChecksFailed; }
	TestReport += FString::Printf(TEXT("%s: %s\n"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *Description);
	UE_LOG(LogTerDialogueUITest, Display, TEXT("%s: %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *Description);
}

void ATerDialogueUITestActor::StartTestDialogue()
{
	bAutomated = false; bSuiteRunning = false; bSuitePassed = false; AutoRoute = 0;
	ChecksPassed = ChecksFailed = 0; TestReport.Reset(); bTimeoutObserved = false;
	StartSession(TEXT("UITestAllNodes"));
}

void ATerDialogueUITestActor::RunAutomatedTests()
{
	bAutomated = true; bSuiteRunning = true; bSuitePassed = false; AutoRoute = 0;
	ChecksPassed = ChecksFailed = 0; TestReport.Reset(); bTimeoutObserved = false;
	StartSession(TEXT("UITestAllNodes"));
}

void ATerDialogueUITestActor::StopTestDialogue()
{
	bAutomated = false; bSuiteRunning = false;
	ClearSession();
}

void ATerDialogueUITestActor::ClearSession()
{
	GetWorld()->GetTimerManager().ClearTimer(SessionTimer);
	const bool bManaged = PlaybackSession != nullptr;
	if (PlaybackSession)
	{
		PlaybackSession->OnStarted.RemoveAll(this); PlaybackSession->OnFinished.RemoveAll(this);
		if (auto* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()) { Playback->StopDialogue(PlaybackSession->RequestId); }
		PlaybackSession = nullptr;
	}
	if (Runner)
	{
		Runner->OnLineReady.RemoveAll(this); Runner->OnChoicesReady.RemoveAll(this);
		Runner->OnDialogueCompleted.RemoveAll(this); Runner->OnDialogueFailed.RemoveAll(this);
		if (!bManaged) { Runner->StopDialogue(); }
	}
	if (Presentation) { Presentation->Detach(); }
	if (Widget)
	{
		Widget->SetPresentationController(nullptr); Widget->DeactivateWidget();
		if (auto* Manager = GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>()) { Manager->RemoveWidget(UITags::UI_Layer_Menu, Widget); }
	}
	Runner = nullptr; Context = nullptr; Presentation = nullptr; Widget = nullptr;
	MovingRunner.Reset(); MovingRequest.Invalidate(); MoveDuration = 0;
	ExpandedActions.Reset();
	ResultActions.Reset();
}

void ATerDialogueUITestActor::StartSession(FName Id)
{
	ClearSession(); Session = Id; bExpectedTimeout = Id == TEXT("UITestTimeout");
	bExpanded = Id == TEXT("UITestExpandedNodes");
	ExpandedCompleted = ExpandedCancelled = 0; ExpandedStartedAt = GetWorld()->GetTimeSeconds();
	Light->SetIntensity(18000);
	bSawChild = bSawNested = bSawChildReturn = bSawRootReturn = false; AdvanceElapsed = 0;
	Cube->SetRelativeLocation(FVector(0, 0, 150)); Cube->SetRelativeRotation(FRotator::ZeroRotator);
	auto* Player = UGameplayStatics::GetPlayerController(this, 0);
	auto* Manager = GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>();
	if (!Player || !Manager || !Manager->IsPolicyInitialized())
	{
		Check(false, TEXT("Test assets / local player / Experience UI policy are ready")); bSuiteRunning = false; return;
	}
	Player->SetViewTarget(this);
	Context = NewObject<UTerDialogueContext>(this); Context->SetTargetActor(this);
	auto* Policy = NewObject<UTerDialoguePlaybackPolicy>(this);
	Policy->WidgetClass = LetterBoxClass; Policy->LayerTag = UITags::UI_Layer_Menu;
	Policy->PresentationOptions.GraphemesPerSecond = bAutomated ? 0.f : 30.f;
	if (bExpanded) { Policy->RequiredActions.AddTag(CubePayloadAction); Policy->RequiredActions.AddTag(LightPayloadAction); }
	else { Policy->RequiredActions.AddTag(CubeAction); }
	FTerDialoguePlayRequest Request;
	if (Id == TEXT("UITestAllNodes")) { Request.Script = MainDialogue; }
	else if (bExpectedTimeout) { Request.Script = TimeoutDialogue; }
	else if (Id == TEXT("UITestResult")) { Request.Script = ResultDialogue; }
	else
	{
		Request.Script = FSoftObjectPath(FString::Printf(TEXT("/Game/Ter/Localization/Dialogue/Scripts/Test/PDA_TerDialogue_%s.PDA_TerDialogue_%s"), *Id.ToString(), *Id.ToString()));
	}
	Request.Policy = Policy; Request.Context = Context; Request.Player = Player;
	Request.TargetActor = this; Request.Owner = this;
	PlaybackSession = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->PlayDialogue(Request);
	if (!PlaybackSession) { Check(false, TEXT("Playback subsystem accepts the authored test request")); bSuiteRunning = false; return; }
	PlaybackSession->OnStarted.AddDynamic(this, &ThisClass::HandlePlaybackStarted);
	PlaybackSession->OnFinished.AddDynamic(this, &ThisClass::HandlePlaybackFinished);
	LogSessionRelationship(TEXT("PREPARING"));
}

void ATerDialogueUITestActor::HandlePlaybackStarted()
{
	if (!PlaybackSession) { return; }
	Runner = PlaybackSession->Runner; Presentation = PlaybackSession->Presentation; Widget = PlaybackSession->Widget;
	Check(Widget != nullptr, TEXT("LetterBox is pushed onto the Experience Menu layer"));
	Runner->OnLineReady.AddDynamic(this, &ThisClass::HandleLine);
	Runner->OnChoicesReady.AddDynamic(this, &ThisClass::HandleChoices);
	Check(true, TEXT("Compiled authoring script is prepared by the playback subsystem: ") + Session.ToString());
	LogSessionRelationship(TEXT("STARTED"));
	if (bExpanded)
	{
		auto* Playback = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>();
		Check(PlaybackSession->GetOuter() == Playback && Playback->FindSession(PlaybackSession->RequestId) == PlaybackSession,
			TEXT("World subsystem owns and indexes the active session"));
		Check(Runner && Runner->GetOuter() == PlaybackSession && Presentation && Presentation->GetOuter() == PlaybackSession,
			TEXT("Session owns its root Runner and Presentation; receiver only retains the session handle"));
	}
}

void ATerDialogueUITestActor::HandlePlaybackFinished(ETerDialoguePlaybackState State, FText Error)
{
	LogSessionRelationship(TEXT("FINISHED"));
	if (State == ETerDialoguePlaybackState::Completed) { HandleCompleted(); }
	else if (State == ETerDialoguePlaybackState::Failed) { HandleFailed(Error); }
}

void ATerDialogueUITestActor::ReceiveAction(FGameplayTag, const FTerDialogueActionRequest& Request)
{
	if (bExpanded) { ReceiveExpandedAction(CubeAction, Request); return; }
	if (Request.Runner != Runner || Request.TargetActor != this) { return; }
	FName Operation;
	for (const auto& Parameter : Request.Parameters) { if (Parameter.FieldId == TEXT("operation")) { Operation = Parameter.NameValue; } }
	if (Operation == TEXT("SelectLeft") || Operation == TEXT("SelectRight") || Operation == TEXT("SelectDefault"))
	{
		Context->DialogueTags.RemoveTag(RouteLeft); Context->DialogueTags.RemoveTag(RouteRight);
		if (Operation == TEXT("SelectLeft")) { Context->DialogueTags.AddTag(RouteLeft); }
		if (Operation == TEXT("SelectRight")) { Context->DialogueTags.AddTag(RouteRight); }
		return;
	}
	Check(MoveDuration == 0, TEXT("No previous cube animation is overwritten"));
	MoveFrom = Cube->GetRelativeLocation(); MoveTo = MoveFrom;
	if (Operation == TEXT("MoveLeft")) { MoveTo.Y -= 250; }
	else if (Operation == TEXT("MoveRight")) { MoveTo.Y += 250; }
	else if (Operation == TEXT("MoveDefault")) { MoveTo.Z += 150; }
	else if (Operation == TEXT("Forget") || Operation == TEXT("Timeout")) { MoveTo.Y = -MoveFrom.Y; MoveTo.Z += 100; }
	else { Check(false, TEXT("Unknown cube action: ") + Operation.ToString()); return; }
	if (Operation == TEXT("MoveLeft") || Operation == TEXT("MoveRight") || Operation == TEXT("MoveDefault"))
	{
		const FName Expected = Context->DialogueTags.HasTagExact(RouteLeft) ? TEXT("MoveLeft") : Context->DialogueTags.HasTagExact(RouteRight) ? TEXT("MoveRight") : TEXT("MoveDefault");
		Check(Operation == Expected, TEXT("Branch follows the selected context tags: ") + Operation.ToString());
		if (bAutomated) { Check(Operation == (AutoRoute == 0 ? TEXT("MoveLeft") : AutoRoute == 1 ? TEXT("MoveRight") : TEXT("MoveDefault")), TEXT("Automated selected choice reaches its distinct movement")); }
	}
	MovingRunner = Runner; MovingRequest = Request.RequestId; MovingNode = Request.NodeId;
	bMoveWaits = Request.bWaitForCompletion; MoveElapsed = 0; MoveDuration = Operation == TEXT("Forget") || Operation == TEXT("Timeout") ? 3.f : 2.f;
	UE_LOG(LogTerDialogueUITest, Display, TEXT("MESSAGE node=%s request=%s operation=%s wait=%d duration=%.1f"),
		*MovingNode.ToString(), *MovingRequest.ToString(), *Operation.ToString(), bMoveWaits, MoveDuration);
}

void ATerDialogueUITestActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
#if !UE_BUILD_SHIPPING
	if (bCommandLineSmoke)
	{
		const bool bTimedOut = FPlatformTime::Seconds() - CommandLineSmokeStartedAt > 120;
		if (bTimedOut || (bCommandLineSmokeStarted && !bSuiteRunning))
		{
			const bool bPassed = !bTimedOut && bSuitePassed && ChecksFailed == 0;
			const FString Report = FString::Printf(TEXT("passed=%s checks=%d failures=%d timeout=%s\n%s"),
				bPassed ? TEXT("true") : TEXT("false"), ChecksPassed, ChecksFailed, bTimedOut ? TEXT("true") : TEXT("false"), *TestReport);
			const FString Path = FPaths::ProjectSavedDir() / TEXT("Tests/DialogueSmoke.txt");
			const bool bSaved = IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true)
				&& FFileHelper::SaveStringToFile(Report, *Path);
			UE_LOG(LogTerDialogueUITest, Display, TEXT("COMMAND LINE SMOKE %s: %s"), bPassed && bSaved ? TEXT("PASS") : TEXT("FAIL"), *Path);
			bCommandLineSmoke = false;
			FPlatformMisc::RequestExitWithStatus(false, bPassed && bSaved ? 0 : 1);
			return;
		}
		if (!bCommandLineSmokeStarted)
		{
			auto* Manager = GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>();
			if (UGameplayStatics::GetPlayerController(this, 0) && Manager && Manager->IsPolicyInitialized())
			{
				bCommandLineSmokeStarted = true;
				if (FParse::Param(FCommandLine::Get(), TEXT("TerDialogueQTESmoke"))) { RunQTEResultTests(); }
				else if (FParse::Param(FCommandLine::Get(), TEXT("TerDialogueExpandedSmoke")))
				{
					auto* Player = UGameplayStatics::GetPlayerController(this, 0);
					Player->EnableCheats();
					Player->ConsoleCommand(TEXT("TerDialoguePlay UITestExpandedNodes"));
					bAutomated = true; bSuiteRunning = PlaybackSession != nullptr;
					Check(PlaybackSession && Session == TEXT("UITestExpandedNodes"), TEXT("Named CheatManager command starts the expected test session"));
				}
				else { RunAutomatedTests(); }
			}
			else if (auto* State = GetWorld()->GetGameState())
			{
				auto* Experience = State->FindComponentByClass<UTerExperienceManagerComponent>();
				if (Experience && Experience->IsExperienceLoaded())
				{
					const auto* Definition = Experience->GetCurrentExperienceChecked();
					FString Actions;
					for (const auto& Action : Definition->Actions) { Actions += GetNameSafe(Action ? Action->GetClass() : nullptr) + TEXT(" "); }
					Check(false, FString::Printf(TEXT("Experience ready without test UI. Player=%s Manager=%s Experience=%s Actions=[%s]"),
						*GetNameSafe(UGameplayStatics::GetPlayerController(this, 0)), *GetNameSafe(Manager), *GetNameSafe(Definition), *Actions));
					bCommandLineSmokeStarted = true;
				}
			}
		}
	}
#endif
	TickExpandedActions(DeltaSeconds);
	TickResultActions(DeltaSeconds);
	if (bAutomated && Session == TEXT("UITestQTEAndSkip") && !ResultActions.IsEmpty())
	{
		if (AutoRoute == 0) { SubmitQTEInput(true); SubmitQTEInput(true); }
		else if (AutoRoute == 1) { SubmitQTEInput(false); }
		else if (AutoRoute >= 3) { SkipTestDialogue(); }
	}
	if (MoveDuration > 0)
	{
		MoveElapsed += DeltaSeconds;
		const float Alpha = FMath::Clamp(MoveElapsed / MoveDuration, 0.f, 1.f);
		Cube->SetRelativeLocation(FMath::Lerp(MoveFrom, MoveTo, FMath::SmoothStep(0.f, 1.f, Alpha)));
		Cube->SetRelativeRotation(FRotator(0, 360.f * Alpha, 0));
		if (bMoveWaits && !bExpectedTimeout && Alpha < 1 && Runner)
		{
			if (Runner->GetState() != ETerDialogueRunnerState::WaitingForAction) { Check(false, TEXT("Wait cannot advance before the cube stops")); MoveDuration = 0; }
		}
		if (Alpha >= 1)
		{
			MoveDuration = 0;
			Check(Cube->GetRelativeLocation().Equals(MoveTo, .01), TEXT("Cube reaches exact animation endpoint: ") + MovingNode.ToString());
			if (bMoveWaits && MovingRunner.IsValid())
			{
				const bool Accepted = MovingRunner->CompleteMessageAction(MovingRequest, true, FText());
				Check(bExpectedTimeout ? !Accepted && bTimeoutObserved : Accepted, bExpectedTimeout ? TEXT("Late timeout acknowledgement is rejected") : TEXT("Animation completion resumes the waiting dialogue"));
				if (bExpectedTimeout && bTimeoutObserved)
				{
					SessionTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this] { StartSession(TEXT("UITestResult")); }));
				}
			}
		}
	}
	if (bAutomated && Runner && Presentation)
	{
		AdvanceElapsed += DeltaSeconds;
		if (AdvanceElapsed >= .15f)
		{
			AdvanceElapsed = 0;
			if (Runner->GetState() == ETerDialogueRunnerState::WaitingForContinue && Runner->GetCurrentLine().AdvancePolicy == ETerDialogueAdvancePolicy::Manual)
			{ Presentation->RequestAdvance(Runner->GetCurrentPresentationId()); }
			else if (Runner->GetState() == ETerDialogueRunnerState::WaitingForChoice)
			{ Presentation->ChooseChoice(Runner->GetCurrentPresentationId(), Session == TEXT("UITestQTEAndSkip")
				? (AutoRoute == 4 ? TEXT("Cube") : AutoRoute == 3 ? TEXT("QTESkip") : TEXT("QTE"))
				: AutoRoute == 0 ? TEXT("Left") : AutoRoute == 1 ? TEXT("Right") : TEXT("Default")); }
		}
	}
}

void ATerDialogueUITestActor::HandleLine(const FTerDialogueLineViewData& Line)
{
	if (bAutomated && Session == TEXT("UITestQTEAndSkip") && Line.NodeId != TEXT("Intro"))
	{
		Check(Line.NodeId == (AutoRoute == 0 ? TEXT("Success") : AutoRoute == 1 ? TEXT("Failure") : AutoRoute == 2 ? TEXT("Expired") : TEXT("Skipped")), TEXT("Result Branch chooses the expected QTE/skip line"));
	}
	if (bExpanded)
	{
		// Visibility restore creates a fresh widget; inspect the session, not a cached UI pointer.
		Check(PlaybackSession && PlaybackSession->Widget != nullptr, TEXT("UI is present before/after hidden parallel flow"));
		if (Line.NodeId == TEXT("Expanded.AfterJoin"))
		{
			Check(ExpandedCompleted == 2 && ExpandedActions.IsEmpty(), TEXT("Join waits for both cube and light endpoints"));
			Check(Cube->GetRelativeLocation().Equals(FVector(0, 250, 150), .01) && FMath::IsNearlyEqual(Light->Intensity, 5000.f),
				TEXT("Receiver applied the JSON FVector offset and custom light intensity payload"));
			Check(GetWorld()->GetTimeSeconds() - ExpandedStartedAt >= 2.6, TEXT("Delay and slowest Join lane elapsed"));
			MergeStartedAt = GetWorld()->GetTimeSeconds();
		}
		if (Line.NodeId == TEXT("Expanded.AfterMerge"))
		{
			Check(ExpandedCompleted == 3 && ExpandedCancelled == 1 && ExpandedActions.IsEmpty(), TEXT("Merge completes once and cancels the slow cube request"));
			Check(FMath::IsNearlyEqual(Light->Intensity, 18000.f), TEXT("Second light payload restores the authored intensity"));
			Check(GetWorld()->GetTimeSeconds() - MergeStartedAt < 2.5, TEXT("Merge does not wait for the three-second loser"));
		}
	}
	UE_LOG(LogTerDialogueUITest, Display, TEXT("LINE dialogue=%s node=%s speaker=%s text=%s"), *Line.DialogueId.ToString(), *Line.NodeId.ToString(), *Line.SpeakerId.ToString(), *Line.Content.ToString());
	if (Line.NodeId == TEXT("Child.Line")) { bSawChild = true; }
	if (Line.NodeId == TEXT("Nested.Line")) { bSawNested = true; }
	if (Line.NodeId == TEXT("Child.Resumed")) { bSawChildReturn = bSawChild && bSawNested; Check(bSawChildReturn, TEXT("Nested End returns to the child continuation")); }
	if (Line.NodeId == TEXT("Root.Resumed")) { bSawRootReturn = bSawChildReturn; Check(bSawRootReturn, TEXT("Child Return restores the root continuation")); }
	if (Line.NodeId == TEXT("Root.AfterWait")) { Check(MoveDuration == 0, TEXT("Branch result line appears only after its cube animation")); }
	if (Line.NodeId == TEXT("Root.ForgetLine"))
	{
		Check(MoveDuration > 0 && !bMoveWaits, TEXT("FireAndForget displays dialogue while the cube is moving"));
		Check(!Presentation->RequestAdvance(Line.PresentationId), TEXT("Timed line rejects manual advance"));
	}
}

void ATerDialogueUITestActor::HandleChoices(const FTerDialogueChoiceSetViewData& Choices)
{
	Check(Choices.Choices.Num() == 3 && !Choices.Choices[0].Label.IsEmpty(), TEXT("Three localized choice labels are available"));
}

void ATerDialogueUITestActor::HandleCompleted()
{
	if (Session == TEXT("UITestQTEAndSkip") && bAutomated)
	{
		Check(ResultActions.IsEmpty(), TEXT("Result/skip operations are retired before session completion"));
		if (++AutoRoute < 5) { SessionTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this] { StartSession(TEXT("UITestQTEAndSkip")); })); }
		else { bSuiteRunning = false; bSuitePassed = ChecksFailed == 0; }
		return;
	}
	if (Session != TEXT("UITestAllNodes") && Session != TEXT("UITestTimeout") && Session != TEXT("UITestResult"))
	{
		if (bExpanded)
		{
			Check(ExpandedCompleted == 3 && ExpandedCancelled == 1, TEXT("Expanded-node session completes with expected receiver lifecycle"));
			Check(Cube->GetRelativeLocation().Equals(ExpandedCancelledCubeLocation, .01), TEXT("Cancelled cube remains stopped during the final timed line"));
		}
		bSuiteRunning = false; bSuitePassed = ChecksFailed == 0;
		SessionTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::ClearSession));
		return;
	}
	if (Session == TEXT("UITestAllNodes"))
	{
		Check(bSawRootReturn && MoveDuration == 0, TEXT("All-nodes flow ends after sub-dialogue return and concurrent animation"));
		const bool MoreRoutes = bAutomated && ++AutoRoute < 3;
		SessionTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, MoreRoutes] { StartSession(MoreRoutes ? TEXT("UITestAllNodes") : TEXT("UITestTimeout")); }));
	}
	else if (Session == TEXT("UITestResult"))
	{
		Check(bTimeoutObserved, TEXT("Expected timeout test completed"));
		bSuiteRunning = false; bSuitePassed = ChecksFailed == 0;
		UE_LOG(LogTerDialogueUITest, Display, TEXT("SUITE %s: passed=%d failed=%d"), bSuitePassed ? TEXT("PASS") : TEXT("FAIL"), ChecksPassed, ChecksFailed);
		SessionTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::ClearSession));
	}
	else { Check(false, TEXT("Timeout action must not reach its next node")); bSuiteRunning = false; }
}

void ATerDialogueUITestActor::HandleFailed(FText Error)
{
	if (bExpectedTimeout && MoveDuration > 0 && MoveElapsed >= .5f - .1f && MoveElapsed < MoveDuration)
	{
		bTimeoutObserved = true;
		Check(Runner->GetState() == ETerDialogueRunnerState::Failed && !Runner->GetPendingActionRequestId().IsValid(), TEXT("Timeout fails the runner and retires its request before animation ends"));
		UE_LOG(LogTerDialogueUITest, Display, TEXT("EXPECTED TIMEOUT: %s"), *Error.ToString());
		return;
	}
	Check(false, Error.ToString()); bSuiteRunning = false; bAutomated = false;
}
