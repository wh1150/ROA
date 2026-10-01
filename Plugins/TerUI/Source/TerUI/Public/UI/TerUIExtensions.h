#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerUIExtensions.generated.h"

class APlayerController;
class ULocalPlayer;

UCLASS()
class TERUI_API UTerUIExtensions : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, BlueprintCosmetic, Category = "Ter UI Extensions")
	static ULocalPlayer* GetLocalPlayerFromController(APlayerController* PlayerController);
};
