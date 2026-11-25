#include "TerAnimNotifyState_CoopSurfaceImpact.h"

FString UTerAnimNotifyState_CoopSurfaceImpact::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Coop Surface Impact (%s%s%s)"),
		bBitA ? TEXT("a") : TEXT(""), bBitB ? TEXT("b") : TEXT(""), bBitC ? TEXT("c") : TEXT(""));
}
