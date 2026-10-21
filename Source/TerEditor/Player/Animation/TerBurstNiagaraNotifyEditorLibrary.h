#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerBurstNiagaraNotifyEditorLibrary.generated.h"

class UAnimSequenceBase;

UCLASS()
class TEREDITOR_API UTerBurstNiagaraNotifyEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Replaces one built-in Play Niagara Particle Effect notify without changing its event timing or settings. */
	UFUNCTION(BlueprintCallable, Category="Ter|Animation", meta=(DevelopmentOnly))
	static bool ReplaceWithBurstNiagaraNotify(UAnimSequenceBase* Animation, int32 NotifyIndex, FString& OutError);
};
