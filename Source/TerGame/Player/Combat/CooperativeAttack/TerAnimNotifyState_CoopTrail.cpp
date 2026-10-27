#include "TerAnimNotifyState_CoopTrail.h"

FString UTerAnimNotifyState_CoopTrail::GetNotifyName_Implementation() const
{
	const FString Bits = bBitA && bBitB && bBitC ? TEXT("all")
		: FString::Printf(TEXT("%s%s%s"), bBitA ? TEXT("a") : TEXT(""), bBitB ? TEXT("b") : TEXT(""), bBitC ? TEXT("c") : TEXT(""));
	return FString::Printf(TEXT("Ter Coop Trail (%s)"), *Bits);
}
