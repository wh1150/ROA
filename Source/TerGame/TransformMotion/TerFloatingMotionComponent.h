// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/SceneComponent.h"
#include "TransformMotion/TerPresentationMotionTypes.h"
#include "TerFloatingMotionComponent.generated.h"

/** Preserves its generic attach parent's position and rotation, then adds a world-Z sine offset. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerFloatingMotionComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UTerFloatingMotionComponent();

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Floating")
	void ConfigureFloatingMotion(const FTerFloatingMotionSettings& InSettings);

	UFUNCTION(BlueprintCallable, Category="Ter|Presentation|Floating")
	void SetFloatingMotionEnabled(bool bEnabled);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool CanTickFloatingMotion() const;

	FTerFloatingMotionSettings FloatingMotionSettings;
	FTransform BaseRelativeTransform;
	float ElapsedTime = 0.0f;
	bool bFloatingMotionEnabled = false;
};
