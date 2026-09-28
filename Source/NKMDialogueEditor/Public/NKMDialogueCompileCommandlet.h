#pragma once

#include "Commandlets/Commandlet.h"
#include "NKMDialogueCompileCommandlet.generated.h"

UCLASS()
class NKMDIALOGUEEDITOR_API UNKMDialogueCompileCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UNKMDialogueCompileCommandlet();
	virtual int32 Main(const FString& Params) override;
};
