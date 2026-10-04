#include "UI/Tests/TerDialogueUITestActor.h"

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

DEFINE_LOG_CATEGORY_STATIC(LogTerDialogueUITest, Log, All);

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(CubeAction, "Ter.Dialogue.Test.Action.Cube");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(RouteLeft, "Ter.Dialogue.Test.Route.Left");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(RouteRight, "Ter.Dialogue.Test.Route.Right");
}

ATerDialogueUITestActor::ATerDialogueUITestActor()
{
	PrimaryActorTick.bCanEverTick = true;
	MainDialogue = FSoftObjectPath(TEXT("/Game/Ter/Localization/Dialogue/Scripts/PDA_TerDialogue_UITestAllNodes.PDA_TerDialogue_UITestAllNodes"));
	TimeoutDialogue = FSoftObjectPath(TEXT("/Game/Ter/Localization/Dialogue/Scripts/PDA_TerDialogue_UITestTimeout.PDA_TerDialogue_UITestTimeout"));
	ResultDialogue = FSoftObjectPath(TEXT("/Game/Ter/Localization/Dialogue/Scripts/PDA_TerDialogue_UITestResult.PDA_TerDialogue_UITestResult"));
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
	auto& Messages = UGameplayMessageSubsystem::Get(this);
	StartListener = Messages.RegisterListener<FGameplayTagContainer>(TerFrontEndTags::StartInCurrentLevel,
		[this](FGameplayTag, const FGameplayTagContainer&) { StartTestDialogue(); });
	ActionListener = Messages.RegisterListener<FTerDialogueActionRequest>(CubeAction, this, &ThisClass::ReceiveAction);
}

void ATerDialogueUITestActor::EndPlay(const EEndPlayReason::Type Reason)
{
	StartListener.Unregister(); ActionListener.Unregister();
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
	StartTestDialogue(); bAutomated = true; bSuiteRunning = Runner && Runner->GetState() != ETerDialogueRunnerState::Failed;
}

void ATerDialogueUITestActor::StopTestDialogue()
{
	bAutomated = false; bSuiteRunning = false;
	ClearSession();
}

void ATerDialogueUITestActor::ClearSession()
{
	GetWorld()->GetTimerManager().ClearTimer(SessionTimer);
	if (Runner)
	{
		Runner->OnLineReady.RemoveAll(this); Runner->OnChoicesReady.RemoveAll(this);
		Runner->OnDialogueCompleted.RemoveAll(this); Runner->OnDialogueFailed.RemoveAll(this);
		Runner->StopDialogue();
	}
	if (Presentation) { Presentation->Detach(); }
	if (Widget)
	{
		Widget->SetPresentationController(nullptr); Widget->DeactivateWidget();
		if (auto* Manager = GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>()) { Manager->RemoveWidget(UITags::UI_Layer_Menu, Widget); }
	}
	Runner = nullptr; Context = nullptr; Presentation = nullptr; Widget = nullptr;
	MovingRunner.Reset(); MovingRequest.Invalidate(); MoveDuration = 0;
}

void ATerDialogueUITestActor::StartSession(FName Id)
{
	ClearSession(); Session = Id; bExpectedTimeout = Id == TEXT("UITestTimeout");
	bSawChild = bSawNested = bSawChildReturn = bSawRootReturn = false; AdvanceElapsed = 0;
	Cube->SetRelativeLocation(FVector(0, 0, 150)); Cube->SetRelativeRotation(FRotator::ZeroRotator);
	auto* Player = UGameplayStatics::GetPlayerController(this, 0);
	auto* Manager = GetGameInstance()->GetSubsystem<UTerUIManagerSubsystem>();
	auto* Script = (bExpectedTimeout ? TimeoutDialogue : Id == TEXT("UITestResult") ? ResultDialogue : MainDialogue).LoadSynchronous();
	auto* UIClass = LetterBoxClass.LoadSynchronous();
	if (!Player || !Script || !UIClass || !Manager || !Manager->IsPolicyInitialized())
	{
		Check(false, TEXT("Test assets / local player / Experience UI policy are ready")); bSuiteRunning = false; return;
	}
	Player->SetViewTarget(this);
	Context = NewObject<UTerDialogueContext>(this); Context->SetTargetActor(this);
	Runner = UTerDialogueRunner::CreateDialogueRunner(this);
	Presentation = UTerDialoguePresentationController::CreatePresentationController(this);
	FTerDialoguePresentationOptions Options; Options.GraphemesPerSecond = bAutomated ? 0.f : 30.f;
	FText Error;
	if (!Presentation->BindRunner(Runner, Options, Error)) { Check(false, Error.ToString()); bSuiteRunning = false; return; }
	Widget = Cast<UTerDialogueLetterBoxWidget>(Manager->PushWidget(UITags::UI_Layer_Menu, UIClass));
	if (!Widget) { Check(false, TEXT("LetterBox is pushed onto the Experience Menu layer")); bSuiteRunning = false; return; }
	Widget->SetPresentationController(Presentation);
	Runner->OnLineReady.AddDynamic(this, &ThisClass::HandleLine);
	Runner->OnChoicesReady.AddDynamic(this, &ThisClass::HandleChoices);
	Runner->OnDialogueCompleted.AddDynamic(this, &ThisClass::HandleCompleted);
	Runner->OnDialogueFailed.AddDynamic(this, &ThisClass::HandleFailed);
	Check(Runner->StartDialogue(Script, Context), TEXT("Compiled authoring script starts: ") + Id.ToString());
}

void ATerDialogueUITestActor::ReceiveAction(FGameplayTag, const FTerDialogueActionRequest& Request)
{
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
			{ Presentation->ChooseChoice(Runner->GetCurrentPresentationId(), AutoRoute == 0 ? TEXT("Left") : AutoRoute == 1 ? TEXT("Right") : TEXT("Default")); }
		}
	}
}

void ATerDialogueUITestActor::HandleLine(const FTerDialogueLineViewData& Line)
{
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
