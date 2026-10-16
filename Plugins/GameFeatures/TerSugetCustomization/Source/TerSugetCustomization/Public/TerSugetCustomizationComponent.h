#pragma once

#include "Components/ControllerComponent.h"
#include "Companion/Customization/TerSugetCustomizationProvider.h"
#include "TerSugetCustomizationComponent.generated.h"

class UInputComponent;
class UTerSugetPaintWidget;

/** Injected by Add Components only while the customization Game Feature is active. */
UCLASS(Blueprintable, ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERSUGETCUSTOMIZATION_API UTerSugetCustomizationComponent : public UControllerComponent, public ITerSugetCustomizationProvider
{
	GENERATED_BODY()

public:
	UTerSugetCustomizationComponent(const FObjectInitializer& ObjectInitializer);
	virtual void ReceivedPlayer() override;
	virtual bool OpenCustomization_Implementation(ATerSuget* Suget) override;
	virtual void CloseCustomization_Implementation() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void BindFeatureInput();
	void OpenFromInput();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Suget|Customization", meta=(AllowPrivateAccess="true"))
	TSubclassOf<UTerSugetPaintWidget> PaintWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UInputComponent> FeatureInput;

	UPROPERTY(Transient)
	TObjectPtr<UTerSugetPaintWidget> PaintWidget;
};
