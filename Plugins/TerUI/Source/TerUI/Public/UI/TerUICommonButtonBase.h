#pragma once

#include "CommonButtonBase.h"
#include "CoreMinimal.h"
#include "TerUICommonButtonBase.generated.h"

UCLASS(Abstract, Blueprintable, meta = (DisableNativeTick))
class TERUI_API UTerUICommonButtonBase : public UCommonButtonBase
{
	GENERATED_BODY()

public:
	UTerUICommonButtonBase(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category = "Ter|UI")
	void SetButtonLabel(const FText& InText);

protected:
	virtual void NativeConstruct() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "UI|MVVM")
	void ReceiveBindViewModel();
};
