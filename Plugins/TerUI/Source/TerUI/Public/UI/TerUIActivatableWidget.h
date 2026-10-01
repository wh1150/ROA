#pragma once

#include "CommonActivatableWidget.h"
#include "CoreMinimal.h"
#include "TerUIActivatableWidget.generated.h"

UENUM(BlueprintType)
enum class ETerUIWidgetInputMode : uint8
{
	Default,
	GameAndMenu,
	Game,
	Menu
};

UCLASS(Abstract, Blueprintable)
class TERUI_API UTerUIActivatableWidget : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	UTerUIActivatableWidget(const FObjectInitializer& ObjectInitializer);

	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

protected:
	virtual void NativeOnActivated() override;

	UFUNCTION(BlueprintImplementableEvent, Category = "UI|MVVM")
	void ReceiveBindViewModel();

	UPROPERTY(EditDefaultsOnly, Category = "UI|Input")
	ETerUIWidgetInputMode InputConfig = ETerUIWidgetInputMode::Default;

	UPROPERTY(EditDefaultsOnly, Category = "UI|Input")
	EMouseCaptureMode GameMouseCaptureMode = EMouseCaptureMode::CapturePermanently;
};
