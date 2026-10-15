#pragma once

#include "CommonActionWidget.h"
#include "TerUIActionWidget.generated.h"

class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;

UCLASS(BlueprintType, Blueprintable)
class TERUI_API UTerUIActionWidget : public UCommonActionWidget
{
	GENERATED_BODY()

public:
	virtual FSlateBrush GetIcon() const override;
	virtual bool ShouldUpdateActionWidgetIcon() const override;

	UPROPERTY(BlueprintReadOnly, EditAnywhere, Category = "Input")
	TObjectPtr<UInputAction> AssociatedInputAction;

private:
	UEnhancedInputLocalPlayerSubsystem* GetEnhancedInputSubsystem() const;
};
