#pragma once

#include "FieldNotificationId.h"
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Objective")
	FLinearColor MarkerColor = FLinearColor(1.f, 0.8f, 0.2f);

private:
	void HandleEntriesChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId);
	void RebuildTargetCache();

	UPROPERTY(Transient)
	TObjectPtr<UTerObjectiveViewModel> ObjectiveViewModel;

	TWeakObjectPtr<UTerObjectiveTargetRegistry> Registry;
	FDelegateHandle RegistryChangedHandle;
	TArray<TWeakObjectPtr<UTerObjectiveTargetComponent>> Targets;
};
