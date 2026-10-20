#pragma once

#include "CommonUserWidget.h"
#include "CoreMinimal.h"
#include "TerUIUserWidget.generated.h"

struct FWidgetAnimationState;

UCLASS(Abstract, Blueprintable)
class TERUI_API UTerUIUserWidget : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	UTerUIUserWidget(const FObjectInitializer& ObjectInitializer);

	// --- HUD에서 켠다. BP Tick은 월드 시간을 사용하고 일시정지 시 BP 애니메이션도 현재 상태를 유지한다.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="UI|Animation")
	bool bUseWorldTime = false;

protected:
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual void NativeDestruct() override;

private:
	void UpdateAnimationPause(bool bPaused);
	TArray<TWeakPtr<FWidgetAnimationState>> PausedAnimations;
};
