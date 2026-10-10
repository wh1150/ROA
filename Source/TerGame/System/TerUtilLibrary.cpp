#include "System/TerUtilLibrary.h"

#include "Math/UnrealMathUtility.h"

/** 직전 결과를 제외한 랜덤 선택. */
int32 UTerUtilLibrary::RandomIndexExcluding(int32 Count, int32 PreviousIndex)
{
	if (Count <= 0)
	{
		return INDEX_NONE;
	}
	if (PreviousIndex < 0 || PreviousIndex >= Count)
	{
		return FMath::RandHelper(Count);
	}
	if (Count == 1)
	{
		return 0;
	}
	const int32 Index = FMath::RandHelper(Count - 1);
	return Index >= PreviousIndex ? Index + 1 : Index;
}
