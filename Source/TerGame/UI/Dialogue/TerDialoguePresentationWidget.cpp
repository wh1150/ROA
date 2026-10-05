#include "UI/Dialogue/TerDialoguePresentationWidget.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialoguePresentationWidget)

void UTerDialoguePresentationWidget::UnbindController()
{
	if (IsValid(Controller)) { Controller->OnPresentationChanged.RemoveDynamic(this, &ThisClass::HandlePresentationChanged); }
}

void UTerDialoguePresentationWidget::SetPresentationController(UTerDialoguePresentationController* InController)
{
	UnbindController();
	Controller = InController;
	if (bConstructed)
	{
		if (IsValid(Controller))
		{
			Controller->OnPresentationChanged.AddUniqueDynamic(this, &ThisClass::HandlePresentationChanged);
			const FTerDialoguePresentationState Copy = Controller->GetPresentation();
			HandlePresentationChanged(Copy);
		}
		else { HandlePresentationChanged(FTerDialoguePresentationState()); }
	}
}

void UTerDialoguePresentationWidget::NativeConstruct()
{
	Super::NativeConstruct();
	bConstructed = true;
	SetPresentationController(Controller);
}

void UTerDialoguePresentationWidget::NativeDestruct()
{
	bConstructed = false;
	UnbindController();
	Super::NativeDestruct();
}

void UTerDialoguePresentationWidget::HandlePresentationChanged(const FTerDialoguePresentationState& Presentation)
{
	if (!bConstructed) { return; }
	// An earlier listener can Stop/restart or reveal during the same multicast broadcast.
	if (IsValid(Controller))
	{
		const auto& Current = Controller->GetPresentation();
		if (Current.PresentationId != Presentation.PresentationId || Current.Phase != Presentation.Phase
			|| Current.RevealedGraphemes != Presentation.RevealedGraphemes) { return; }
	}
	else if (Presentation.Phase != ETerDialoguePresentationPhase::None) { return; }
	ReceivePresentationChanged(Presentation);
}

bool UTerDialoguePresentationWidget::RequestAdvance(const FGuid DisplayedPresentationId)
{
	return bConstructed && IsValid(Controller) && Controller->RequestAdvance(DisplayedPresentationId);
}

bool UTerDialoguePresentationWidget::ChooseChoice(const FGuid DisplayedPresentationId, const FName ChoiceId)
{
	return bConstructed && IsValid(Controller) && Controller->ChooseChoice(DisplayedPresentationId, ChoiceId);
}
