#pragma once

#include "CommonUserWidget.h"
#include "TerElectronicGaugeWidget.generated.h"

class UTerEquipmentViewModel;
class UTerStepSlider;

// --- WBP가 전력 표시 레이아웃을 소유하고 장비 ViewModel을 공유한다. -----------------------------
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerElectronicGaugeWidget : public UCommonUserWidget
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category="Inventory|Power")
    void SetEquipmentViewModel(UTerEquipmentViewModel* ViewModel);

    UTerStepSlider* GetPowerUsageBar() const { return PowerUsageBar; }

protected:
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    UPROPERTY(BlueprintReadOnly, meta=(BindWidget), Category="Inventory|Power")
    TObjectPtr<UTerStepSlider> PowerUsageBar;

    // --- WBP의 수동 생성 장비 ViewModel 소스 이름과 일치해야 한다.
    UPROPERTY(EditDefaultsOnly, Category="Inventory|Power", meta=(ToolTip="전력 위젯 View Binding의 Manual 소스 이름입니다."))
    FName EquipmentViewModelName = TEXT("TerEquipmentViewModel");

private:
    UPROPERTY(Transient)
    TObjectPtr<UTerEquipmentViewModel> EquipmentViewModel;
};
