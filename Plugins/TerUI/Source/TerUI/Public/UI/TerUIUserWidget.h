#pragma once

#include "CommonUserWidget.h"
#include "CoreMinimal.h"
#include "TerUIUserWidget.generated.h"

UCLASS(Abstract, Blueprintable)
class TERUI_API UTerUIUserWidget : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	UTerUIUserWidget(const FObjectInitializer& ObjectInitializer);
};
