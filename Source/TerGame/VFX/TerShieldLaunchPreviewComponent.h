#pragma once

#include "Components/PrimitiveComponent.h"
#include "TerShieldLaunchPreviewComponent.generated.h"

/** Selection-only launch disk, drawn by a scene proxy without world debug-line buffers. */
UCLASS()
class UTerShieldLaunchPreviewComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UTerShieldLaunchPreviewComponent();
	void SetRadius(float Value);
	float GetRadius() const { return Radius; }
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

protected:
	virtual void OnRegister() override;

private:
	UPROPERTY(Transient)
	float Radius = 0.0f;
};
