#include "UI/Tests/TerDialogueUITestActor.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Dialogue/TerDialogueActionPayload.h"
#include "Engine/World.h"
#include "UI/Tests/TerDialogueUITestPayload.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerDialogueExpandedTest, Log, All);

void ATerDialogueUITestActor::PlayTestDialogue(const FString& DialogueName)
{
	const FString Name = DialogueName.TrimStartAndEnd();
	// A name is not a path. Avoid traversal/ambiguous object names before constructing a soft reference.
	bool bValidName = !Name.IsEmpty();
	for (const TCHAR C : Name) { bValidName &= FChar::IsAlnum(C) || C == TEXT('_'); }
	if (!bValidName)
	{
		UE_LOG(LogTerDialogueExpandedTest, Warning, TEXT("Use a Dialogue name, for example UITestExpandedNodes."));
		return;
	}
	bAutomated = false; bSuiteRunning = false; bSuitePassed = false;
	ChecksPassed = ChecksFailed = 0; TestReport.Reset();
	StartSession(FName(*Name));
}

void ATerDialogueUITestActor::RunExpandedTests()
{
	PlayTestDialogue(TEXT("UITestExpandedNodes"));
	bAutomated = true; bSuiteRunning = PlaybackSession != nullptr;
}

void ATerDialogueUITestActor::LogSessionRelationship(const TCHAR* Phase) const
{
	const auto* Manager = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>();
	UE_LOG(LogTerDialogueExpandedTest, Display,
		TEXT("%s receiver=%s subsystem=%s session=%s sessionId=%s rootRunner=%s dialogue=%s state=%s"),
		Phase, *GetPathName(), *GetPathNameSafe(Manager), *GetPathNameSafe(PlaybackSession),
		PlaybackSession ? *PlaybackSession->RequestId.ToString() : TEXT("None"),
		PlaybackSession ? *GetPathNameSafe(PlaybackSession->Runner) : TEXT("None"), *Session.ToString(),
		PlaybackSession ? *UEnum::GetValueAsString(PlaybackSession->State) : TEXT("None"));
}

void ATerDialogueUITestActor::ReceiveExpandedAction(FGameplayTag Channel, const FTerDialogueActionRequest& Request)
{
	if (!bExpanded || !PlaybackSession || Request.SessionId != PlaybackSession->RequestId
		|| Request.TargetActor != this || Request.CompletionOwner != this) { return; }
	// The tag's registered schema has already materialized the JSON as the exact native struct.
	const auto* Move = Request.Payload.GetPtr<FTerDialogueMovePayload>();
	const auto* LightPayload = Request.Payload.GetPtr<FTerDialogueUITestLightPayload>();
	const float Duration = Move ? Move->Duration : LightPayload ? LightPayload->Duration : 0.f;
	FText PayloadError;
	if (!TerDialogueActionPayload::Validate(Channel, Request.PayloadVersion, Request.Payload, PayloadError)
		|| Request.PayloadVersion != 1 || !FMath::IsFinite(Duration) || Duration <= 0.f
		|| (Move && Move->TargetKey != TEXT("Cube"))
		|| (LightPayload && (LightPayload->TargetKey != TEXT("Light") || !FMath::IsFinite(LightPayload->TargetIntensity) || LightPayload->TargetIntensity < 0.f)))
	{
		GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->CompleteReceiverAction(
			Request.SessionId, Request.RequestId, this, false, FText::FromString(TEXT("Invalid test payload type, version, target or animation values.")));
		return;
	}
	Check(Request.Parameters.IsEmpty(), TEXT("Typed payload is used without legacy name/string parameters"));
	Check(Request.Runner != Runner && Request.bWaitForCompletion, TEXT("Lane runner differs from session root; Action waits for receiver completion"));
	Check(PlaybackSession->Widget == nullptr, TEXT("SetUIVisibility removes UI while world animations run"));
	if (Request.NodeId == TEXT("Expanded.MergeCube")) { MergeStartedAt = GetWorld()->GetTimeSeconds(); }
	FExpandedAction Job;
	Job.SessionId = Request.SessionId; Job.NodeId = Request.NodeId; Job.LaneRunner = Request.Runner;
	Job.bLight = LightPayload != nullptr;
	Job.Duration = Duration;
	Job.From = Job.bLight ? FVector(Light->Intensity, 0, 0) : Cube->GetRelativeLocation();
	Job.To = Job.bLight ? FVector(LightPayload->TargetIntensity, 0, 0) : Move->bRelative ? Job.From + Move->Offset : Move->Offset;
	UE_LOG(LogTerDialogueExpandedTest, Display, TEXT("PAYLOAD sessionId=%s requestId=%s type=%s version=%d target=%s duration=%.2f from=%s to=%s"),
		*Request.SessionId.ToString(), *Request.RequestId.ToString(), *Request.Payload.GetScriptStruct()->GetPathName(), Request.PayloadVersion,
		*(Move ? Move->TargetKey : LightPayload->TargetKey).ToString(), Duration, *Job.From.ToString(), *Job.To.ToString());
	ExpandedActions.Add(Request.RequestId, Job);
	UE_LOG(LogTerDialogueExpandedTest, Display,
		TEXT("DISPATCH receiver=%s subsystem=%s sessionId=%s requestId=%s rootRunner=%s laneRunner=%s node=%s tag=%s duration=%.1f"),
		*GetPathName(), *GetPathNameSafe(GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()),
		*Request.SessionId.ToString(), *Request.RequestId.ToString(), *GetPathNameSafe(Runner), *GetPathNameSafe(Request.Runner),
		*Request.NodeId.ToString(), *Channel.ToString(), Job.Duration);
}

void ATerDialogueUITestActor::TickExpandedActions(float DeltaSeconds)
{
	TArray<FGuid> Ids; ExpandedActions.GenerateKeyArray(Ids);
	for (const FGuid Id : Ids)
	{
		auto* Job = ExpandedActions.Find(Id);
		if (!Job) { continue; } // A Merge callback may cancel another job during this loop.
		Job->Elapsed += DeltaSeconds;
		const float Alpha = FMath::Clamp(Job->Elapsed / Job->Duration, 0.f, 1.f);
		const FVector Value = FMath::Lerp(Job->From, Job->To, Alpha);
		if (Job->bLight) { Light->SetIntensity(Value.X); }
		else { Cube->SetRelativeLocation(Value); }
		if (Alpha < 1.f) { continue; }
		const FExpandedAction Completed = *Job;
		ExpandedActions.Remove(Id); ++ExpandedCompleted;
		Check(Completed.bLight ? FMath::IsNearlyEqual(Light->Intensity, static_cast<float>(Completed.To.X), .01f)
			: Cube->GetRelativeLocation().Equals(Completed.To, .01),
			TEXT("Component reaches the endpoint authored in the typed payload: ") + Completed.NodeId.ToString());
		// The subsystem validates session/request/receiver and routes completion to the lane runner.
		const bool Accepted = GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->CompleteReceiverAction(
			Completed.SessionId, Id, this, true, FText());
		Check(Accepted, TEXT("Subsystem routes receiver completion to the correct lane: ") + Completed.NodeId.ToString());
		UE_LOG(LogTerDialogueExpandedTest, Display, TEXT("COMPLETE sessionId=%s requestId=%s laneRunner=%s accepted=%d"),
			*Completed.SessionId.ToString(), *Id.ToString(), *GetPathNameSafe(Completed.LaneRunner.Get()), Accepted);
	}
}

void ATerDialogueUITestActor::CancelDialogueAction_Implementation(const FTerDialogueActionRequest& Request)
{
	ResultActions.Remove(Request.RequestId);
	if (const auto* Job = ExpandedActions.Find(Request.RequestId); Job && Job->SessionId == Request.SessionId)
	{
		ExpandedActions.Remove(Request.RequestId); ++ExpandedCancelled;
		ExpandedCancelledCubeLocation = Cube->GetRelativeLocation();
		Check(!GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>()->CompleteReceiverAction(
			Request.SessionId, Request.RequestId, this, true, FText()), TEXT("Cancelled lane rejects a stale receiver completion"));
		UE_LOG(LogTerDialogueExpandedTest, Display, TEXT("CANCEL receiver=%s sessionId=%s requestId=%s laneRunner=%s node=%s"),
			*GetPathName(), *Request.SessionId.ToString(), *Request.RequestId.ToString(), *GetPathNameSafe(Request.Runner), *Request.NodeId.ToString());
	}
}

void ATerDialogueUITestActor::ReleaseDialogue_Implementation(FGuid SessionId, UTerDialogueRunner* InRunner, bool bCancelled)
{
	UE_LOG(LogTerDialogueExpandedTest, Display, TEXT("RELEASE receiver=%s sessionId=%s rootRunner=%s cancelled=%d"),
		*GetPathName(), *SessionId.ToString(), *GetPathNameSafe(InRunner), bCancelled);
	if (bCancelled)
	{
		for (auto It = ExpandedActions.CreateIterator(); It; ++It)
		{ if (It.Value().SessionId == SessionId) { It.RemoveCurrent(); } }
	}
}
