#pragma once

#include "FieldNotificationId.h"
#include "UI/TerUIUserWidget.h"
#include "TerObjectiveMarkerWidget.generated.h"

class UTerObjectiveViewModel;

/** Full-player-screen overlay: fixed-size diamonds in view and direction arrows at the edge. */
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Objective Marker", meta=(ClampMin="8"))
	float EdgePadding = 48.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Ter|Objective Marker")
	FLinearColor MarkerColor = FLinearColor(1.f, 0.8f, 0.2f);

	UPROPERTY(Transient, BlueprintReadOnly, Category="Ter|Objective Marker")
	TObjectPtr<UTerObjectiveViewModel> ObjectiveViewModel;

private:
	void HandleMarkersChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId);
};
