#if WITH_DEV_AUTOMATION_TESTS

#include "GameModes/TerExperienceActionAsync.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerExperienceActionActivationBarrierTest,
	"Ter.Experience.AsyncActionBarrier",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerExperienceActionActivationBarrierTest::RunTest(const FString& Parameters)
{
	int32 CompletionCount = 0;
	const TSharedRef<FTerExperienceActionActivationBarrier> Barrier =
		MakeShared<FTerExperienceActionActivationBarrier>(FSimpleDelegate::CreateLambda(
			[&CompletionCount]() { ++CompletionCount; }));

	FSimpleDelegate First = Barrier->AddPendingAction();
	FSimpleDelegate Second = Barrier->AddPendingAction();
	First.Execute();
	First.Execute();
	TestEqual(TEXT("Duplicate token completion is ignored"), Barrier->GetPendingActionCount(), 1);
	TestEqual(TEXT("Unsealed barrier does not complete"), CompletionCount, 0);

	Barrier->Seal();
	TestEqual(TEXT("Sealed barrier waits for remaining actions"), CompletionCount, 0);
	Second.Execute();
	Second.Execute();
	TestEqual(TEXT("Barrier completes exactly once"), CompletionCount, 1);
	TestTrue(TEXT("Barrier records completion"), Barrier->IsComplete());

	int32 EmptyCompletionCount = 0;
	const TSharedRef<FTerExperienceActionActivationBarrier> EmptyBarrier =
		MakeShared<FTerExperienceActionActivationBarrier>(FSimpleDelegate::CreateLambda(
			[&EmptyCompletionCount]() { ++EmptyCompletionCount; }));
	EmptyBarrier->Seal();
	TestEqual(TEXT("Barrier with no async actions completes on seal"), EmptyCompletionCount, 1);

	int32 CancelledCompletionCount = 0;
	TSharedPtr<FTerExperienceActionActivationBarrier> CancelledBarrier =
		MakeShared<FTerExperienceActionActivationBarrier>(FSimpleDelegate::CreateLambda(
			[&CancelledCompletionCount]() { ++CancelledCompletionCount; }));
	FSimpleDelegate LateCompletion = CancelledBarrier->AddPendingAction();
	CancelledBarrier->Seal();
	CancelledBarrier.Reset();
	LateCompletion.Execute();
	TestEqual(TEXT("Destroyed activation ignores late completion"), CancelledCompletionCount, 0);
	return true;
}

#endif
