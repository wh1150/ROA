#pragma once

#include "UObject/Interface.h"
#include "TerRestPointPresenter.generated.h"

class AActor;

UINTERFACE(BlueprintType, Blueprintable)
class TERGAME_API UTerRestPointPresenter : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API ITerRestPointPresenter
{
	GENERATED_BODY()

public:
	// Immediate calls apply the state returned by IsRestPointActive without playing the activation animation.
	UFUNCTION(BlueprintNativeEvent, Category="Ter|Rest")
	void OnRestPointActivated(AActor* RestPoint, bool bImmediate);
};
