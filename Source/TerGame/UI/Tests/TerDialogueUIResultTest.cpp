#include "UI/Tests/TerDialogueUITestActor.h"
#include "UI/Tests/TerDialogueUITestPayload.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Components/StaticMeshComponent.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(QTEAction, "Ter.Dialogue.Test.Action.QTE");
UE_DEFINE_GAMEPLAY_TAG_STATIC(SkipCubeAction, "Ter.Dialogue.Test.Action.SkippableCube");
UE_DEFINE_GAMEPLAY_TAG_STATIC(QTESuccess, "Ter.Dialogue.Result.QTE.Success");
UE_DEFINE_GAMEPLAY_TAG_STATIC(QTEFailure, "Ter.Dialogue.Result.QTE.Failure");
UE_DEFINE_GAMEPLAY_TAG_STATIC(QTEExpired, "Ter.Dialogue.Result.QTE.Expired");
UE_DEFINE_GAMEPLAY_TAG_STATIC(QTESkipped, "Ter.Dialogue.Result.QTE.Skipped");
DEFINE_LOG_CATEGORY_STATIC(LogTerDialogueResultsTest, Log, All);

void ATerDialogueUITestActor::ReceiveResultAction(FGameplayTag, const FTerDialogueActionRequest& Request)
{
	if (!PlaybackSession || Request.SessionId != PlaybackSession->RequestId || Request.CompletionOwner != this || Request.TargetActor != this) { return; }
	FResultAction Job; Job.SessionId = Request.SessionId; Job.From = Cube->GetRelativeLocation();
	if (const auto* QTE = Request.Payload.GetPtr<FTerDialogueUITestQTEPayload>())
	{ Job.Duration = QTE->Duration; Job.Required = QTE->RequiredSuccesses; }
	else if (const auto* Move = Request.Payload.GetPtr<FTerDialogueMovePayload>())
	{ Job.bCube = true; Job.Duration = Move->Duration; Job.To = Move->bRelative ? Job.From + Move->Offset : Move->Offset; }
	if (!FMath::IsFinite(Job.Duration) || Job.Duration <= 0 || Job.Required < 1)
	{ GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->CompleteReceiverAction(Request.SessionId, Request.RequestId, this, false, FText::FromString(TEXT("Invalid QTE/skip test payload."))); return; }
	ResultActions.Add(Request.RequestId, Job);
	UE_LOG(LogTerDialogueResultsTest, Display, TEXT("RESULT ACTION receiver=%s session=%s request=%s runner=%s type=%s"),
		*GetPathName(), *Request.SessionId.ToString(), *Request.RequestId.ToString(), *GetPathNameSafe(Request.Runner), *Request.Payload.GetScriptStruct()->GetName());
}
void ATerDialogueUITestActor::TickResultActions(float DeltaSeconds)
{
	TArray<FGuid> Ids; ResultActions.GenerateKeyArray(Ids);
	for (const FGuid Id : Ids)
	{
		auto* Job = ResultActions.Find(Id); if (!Job) { continue; }
		Job->Elapsed += DeltaSeconds;
		if (Job->bCube) { Cube->SetRelativeLocation(FMath::Lerp(Job->From, Job->To, FMath::Clamp(Job->Elapsed / Job->Duration, 0.f, 1.f))); }
		if (Job->Elapsed >= Job->Duration) { FinishResultAction(Id, ETerDialogueActionStatus::Completed, Job->bCube ? FGameplayTag() : QTEExpired); }
	}
}
void ATerDialogueUITestActor::SubmitQTEInput(bool bSuccess)
{
	TArray<FGuid> Ids; ResultActions.GenerateKeyArray(Ids);
	for (const FGuid Id : Ids)
	{
		auto* Job = ResultActions.Find(Id); if (!Job || Job->bCube) { continue; }
		if (bSuccess) { ++Job->Successes; Cube->AddRelativeLocation(FVector(0, 0, 20)); }
		else { ++Job->Failures; }
		if (!bSuccess || Job->Successes >= Job->Required) { FinishResultAction(Id, ETerDialogueActionStatus::Completed, bSuccess ? QTESuccess : QTEFailure); }
	}
}
void ATerDialogueUITestActor::RunQTEResultTests()
{
	PlayTestDialogue(TEXT("UITestQTEAndSkip")); AutoRoute = 0;
	bAutomated = true; bSuiteRunning = PlaybackSession != nullptr;
}
bool ATerDialogueUITestActor::SupportsDialogueActionSkip_Implementation(const FTerDialogueActionRequest& Request) const
{ return ResultActions.Contains(Request.RequestId); }
void ATerDialogueUITestActor::SkipTestDialogue()
{ if (PlaybackSession) { PlaybackSession->RequestSkip(true); } }
void ATerDialogueUITestActor::ReceiveSkipAction(FGameplayTag, const FTerDialogueActionSkipRequest& Request)
{
	if (Request.World != GetWorld() || Request.CompletionOwner != this) { return; }
	const auto* Job = ResultActions.Find(Request.RequestId);
	if (!Job || Job->SessionId != Request.SessionId) { return; }
	FinishResultAction(Request.RequestId, ETerDialogueActionStatus::Skipped, Job->bCube ? FGameplayTag() : QTESkipped, Request.SkipRequestId);
}
void ATerDialogueUITestActor::FinishResultAction(FGuid Id, ETerDialogueActionStatus Status, FGameplayTag Outcome, FGuid SkipId)
{
	FResultAction Job; if (!ResultActions.RemoveAndCopyValue(Id, Job)) { return; }
	if (Job.bCube) { Cube->SetRelativeLocation(Job.To); }
	FTerDialogueActionCompletion Completion; Completion.SessionId = Job.SessionId; Completion.RequestId = Id;
	Completion.Status = Status; Completion.OutcomeTag = Outcome; Completion.SkipRequestId = SkipId;
	if (!Job.bCube)
	{
		Completion.PayloadVersion = 1; Completion.Payload.InitializeAs<FTerDialogueUITestQTEResult>();
		auto& Result = Completion.Payload.GetMutable<FTerDialogueUITestQTEResult>();
		Result.SuccessCount = Job.Successes; Result.FailureCount = Job.Failures;
		Result.Score = Status == ETerDialogueActionStatus::Skipped ? 0 : Job.Successes * 50;
		Result.ElapsedSeconds = Job.Elapsed;
	}
	if (bAutomated && Session == TEXT("UITestQTEAndSkip"))
	{
		Check(Job.bCube ? Cube->GetRelativeLocation().Equals(Job.To) : !Outcome.IsValid() || Outcome == (AutoRoute == 0 ? QTESuccess : AutoRoute == 1 ? QTEFailure : AutoRoute == 2 ? QTEExpired : QTESkipped), TEXT("QTE outcome / skipped cube endpoint is correct before completion"));
	}
	const bool Accepted = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->CompleteReceiverActionWithResult(this, Completion);
	Check(Accepted, TEXT("Type-safe result resumes its exact Action request"));
	UE_LOG(LogTerDialogueResultsTest, Display, TEXT("RESULT session=%s request=%s status=%s outcome=%s accepted=%d"),
		*Job.SessionId.ToString(), *Id.ToString(), *UEnum::GetValueAsString(Status), *Outcome.ToString(), Accepted);
}
