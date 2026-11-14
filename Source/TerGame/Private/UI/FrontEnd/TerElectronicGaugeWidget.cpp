#include "UI/FrontEnd/TerElectronicGaugeWidget.h"

#include "MVVMSubsystem.h"
#include "View/MVVMView.h"
#include "UI/FrontEnd/TerStepSlider.h"
#include "UI/Viewmodel/TerEquipmentViewModel.h"

void UTerElectronicGaugeWidget::SetEquipmentViewModel(UTerEquipmentViewModel* ViewModel)
{
    EquipmentViewModel = ViewModel;
    if (UMVVMView* View = UMVVMSubsystem::GetViewFromUserWidget(this))
    {
        TScriptInterface<INotifyFieldValueChanged> Source;
        Source.SetObject(ViewModel);
        Source.SetInterface(ViewModel);
        View->SetViewModel(EquipmentViewModelName, Source);
    }
}

void UTerElectronicGaugeWidget::NativeConstruct()
{
    Super::NativeConstruct();
    SetEquipmentViewModel(EquipmentViewModel);
}

void UTerElectronicGaugeWidget::NativeDestruct()
{
    SetEquipmentViewModel(nullptr);
    Super::NativeDestruct();
}
