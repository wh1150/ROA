#pragma once

#include "FieldNotificationId.h"
#include "Styling/SlateBrush.h"
#include "UI/TerUIUserWidget.h"
#include "TerObjectiveMarkerWidget.generated.h"

class UTerObjectiveViewModel;
class UTerObjectiveTargetComponent;
class UTerObjectiveTargetRegistry;

UCLASS(Blueprintable)
class TERGAME_API UTerObjectiveMarkerWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
		const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
		const FWidgetStyle& Style, bool bParentEnabled) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective", meta=(ClampMin="8"))
	float EdgePadding = 48.f;

	/** Icon drawn centered on a target that is on screen. Image, size and tint are set in the WBP. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective")
	FSlateBrush OnScreenBrush;

	/** Arrow drawn at the screen edge for an off-screen target. The image must point up; it is rotated toward the target. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Objective")
	FSlateBrush EdgeArrowBrush;

private:
	void HandleEntriesChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId);
	void RebuildTargetCache();

	UPROPERTY(Transient)
	TObjectPtr<UTerObjectiveViewModel> ObjectiveViewModel;

	TWeakObjectPtr<UTerObjectiveTargetRegistry> Registry;
	FDelegateHandle RegistryChangedHandle;
	TArray<TWeakObjectPtr<UTerObjectiveTargetComponent>> Targets;
};
