#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "System/TerUtilLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerRandomIndexExcludingTest,
	"Ter.Random.IndexExcludingPrevious",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerRandomIndexExcludingTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("An empty selection returns no index"), UTerUtilLibrary::RandomIndexExcluding(0), INDEX_NONE);
	TestEqual(TEXT("A negative count returns no index"), UTerUtilLibrary::RandomIndexExcluding(-1), INDEX_NONE);
	TestEqual(TEXT("One option remains selectable"), UTerUtilLibrary::RandomIndexExcluding(1, 0), 0);
	TestEqual(TEXT("First choice with one option is zero"), UTerUtilLibrary::RandomIndexExcluding(1), 0);
	TestEqual(TEXT("Two options alternate from zero"), UTerUtilLibrary::RandomIndexExcluding(2, 0), 1);
	TestEqual(TEXT("Two options alternate from one"), UTerUtilLibrary::RandomIndexExcluding(2, 1), 0);

	constexpr int32 Count = 7;
	int32 PreviousIndex = INDEX_NONE;
	for (int32 Selection = 0; Selection < 256; ++Selection)
	{
		const int32 Index = UTerUtilLibrary::RandomIndexExcluding(Count, PreviousIndex);
		if (!TestTrue(TEXT("Selected index is in range and differs from the previous one"),
			Index >= 0 && Index < Count && Index != PreviousIndex))
		{
			return false;
		}
		PreviousIndex = Index;
	}
	const int32 Index = UTerUtilLibrary::RandomIndexExcluding(Count, Count);
	TestTrue(TEXT("An out-of-range previous index still produces a valid selection"), Index >= 0 && Index < Count);
	return true;
}

#endif
