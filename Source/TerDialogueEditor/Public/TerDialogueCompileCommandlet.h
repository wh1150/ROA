#pragma once

#include "Commandlets/Commandlet.h"
#include "TerDialogueCompileCommandlet.generated.h"

UCLASS()
class TERDIALOGUEEDITOR_API UTerDialogueCompileCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UTerDialogueCompileCommandlet();
	virtual int32 Main(const FString& Params) override;
};
