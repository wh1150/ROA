#pragma once

#include "UObject/Interface.h"
#include "TerEventActivatable.generated.h"

UINTERFACE(BlueprintType, Blueprintable)
class TERGAME_API UTerEventActivatable : public UInterface
{
	GENERATED_BODY()
};

/** Synchronous activation entry point for level events, including Blueprint-only actors. */
class TERGAME_API ITerEventActivatable
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|World Event")
	void SetEventActive(bool bActive, bool bImmediate);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Ter|World Event")
	bool IsEventActive() const;
};
