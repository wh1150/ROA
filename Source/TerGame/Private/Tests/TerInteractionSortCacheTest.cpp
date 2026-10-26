#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Player/Component/TerInteractionComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerInteractionSortCacheTest, "Ter.Interaction.SortCache",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerInteractionSortCacheTest::RunTest(const FString& Parameters)
{
	auto* Component = NewObject<UTerInteractionComponent>();
	auto Fill = [Component](int32 FirstPriority, const TCHAR* Prompt)
	{
		Component->PendingOptions.Reset();
		auto& A = Component->PendingOptions.AddDefaulted_GetRef();
		A.StableId = TEXT("A");
		A.Priority = FirstPriority;
		A.Prompt = FText::FromString(Prompt);
		auto& B = Component->PendingOptions.AddDefaulted_GetRef();
		B.StableId = TEXT("B");
		B.Priority = 2;
	};
	Fill(1, TEXT("Before"));
	Component->UpdateSortedOptions(FVector::ZeroVector);
	TestEqual(TEXT("Higher priority remains first"), Component->Options[0].StableId, FName(TEXT("B")));
	const auto Permutation = Component->SortedIndices;
	Fill(1, TEXT("Changed without moving"));
	Component->UpdateSortedOptions(FVector::ZeroVector);
	TestTrue(TEXT("Unchanged keys reuse the order"), Component->SortedIndices == Permutation);
	TestEqual(TEXT("New prompt is retained even when sort is cached"), Component->Options[1].Prompt.ToString(), FString(TEXT("Changed without moving")));
	Fill(3, TEXT("After"));
	Component->UpdateSortedOptions(FVector::ZeroVector);
	TestEqual(TEXT("Changing priority invalidates the order"), Component->Options[0].StableId, FName(TEXT("A")));
	Component->PendingOptions.Reset();
	Component->UpdateSortedOptions(FVector::ZeroVector);
	TestTrue(TEXT("Removed options clear the permutation and prompt data"), Component->Options.IsEmpty() && Component->SortedIndices.IsEmpty());
	Fill(1, TEXT("Returned"));
	Component->UpdateSortedOptions(FVector::ZeroVector);
	TestEqual(TEXT("Candidates can reappear after an empty refresh"), Component->Options.Num(), 2);
	return true;
}
#endif
