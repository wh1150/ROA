#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TerChestPresenter.generated.h"

UINTERFACE(BlueprintType, Blueprintable)
class TERGAME_API UTerChestPresenter : public UInterface
{
	GENERATED_BODY()
};

class TERGAME_API ITerChestPresenter
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Interaction|Chest")
	FTransform GetChestItemSpawnTransform() const;

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Interaction|Chest")
	void OnChestOpened(bool bRestored);

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Interaction|Chest")
	void OnChestClosed();
};
