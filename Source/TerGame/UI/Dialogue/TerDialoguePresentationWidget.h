#pragma once

#include "Dialogue/TerDialoguePresentationController.h"
#include "UI/TerUIUserWidget.h"
#include "TerDialoguePresentationWidget.generated.h"

/** UI layout stays in Blueprint. Construction/destruction only manages this widget's subscription. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerDialoguePresentationWidget : public UTerUIUserWidget
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Presentation")
	void SetPresentationController(UTerDialoguePresentationController* InController);
	UFUNCTION(BlueprintPure, Category="Ter|Dialogue|Presentation")
	UTerDialoguePresentationController* GetPresentationController() const { return Controller; }
	/** Pass the ID captured when the clicked button was rendered, not a freshly queried ID. */
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Presentation")
	bool RequestAdvance(FGuid DisplayedPresentationId);
	UFUNCTION(BlueprintCallable, Category="Ter|Dialogue|Presentation")
	bool ChooseChoice(FGuid DisplayedPresentationId, FName ChoiceId);
	UFUNCTION(BlueprintNativeEvent, Category="Ter|Dialogue|Presentation")
	void ReceivePresentationChanged(const FTerDialoguePresentationState& Presentation);
	virtual void ReceivePresentationChanged_Implementation(const FTerDialoguePresentationState& Presentation) {}
protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
private:
	UFUNCTION()
	void HandlePresentationChanged(const FTerDialoguePresentationState& Presentation);
	void UnbindController();
	UPROPERTY(Transient)
	TObjectPtr<UTerDialoguePresentationController> Controller;
	bool bConstructed = false;
};
