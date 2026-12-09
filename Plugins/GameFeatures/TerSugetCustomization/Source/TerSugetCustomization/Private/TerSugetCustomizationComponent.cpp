#include "TerSugetCustomizationComponent.h"

#include "Companion/Customization/TerSugetPaintWidget.h"
#include "Components/InputComponent.h"
#include "Player/TerPlayerController.h"

UTerSugetCustomizationComponent::UTerSugetCustomizationComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UTerSugetCustomizationComponent::BeginPlay()
{
	Super::BeginPlay();
	BindFeatureInput();
}

void UTerSugetCustomizationComponent::ReceivedPlayer()
{
	Super::ReceivedPlayer();
	BindFeatureInput();
}

void UTerSugetCustomizationComponent::BindFeatureInput()
{
#if !UE_BUILD_SHIPPING
	ATerPlayerController* Controller = GetController<ATerPlayerController>();
	if (!Controller || !Controller->IsLocalController() || !Controller->GetLocalPlayer() || FeatureInput) return;
	FeatureInput = NewObject<UInputComponent>(Controller, NAME_None);
	FeatureInput->RegisterComponent();
	FeatureInput->BindKey(EKeys::G, IE_Pressed, this, &ThisClass::OpenFromInput);
	Controller->PushInputComponent(FeatureInput);
#endif
}

void UTerSugetCustomizationComponent::OpenFromInput()
{
	if (ATerPlayerController* Controller = GetController<ATerPlayerController>()) Controller->OpenSugetCustomization();
}

bool UTerSugetCustomizationComponent::OpenCustomization_Implementation(ATerSuget* Suget)
{
#if UE_BUILD_SHIPPING
	return false;
#else
	ATerPlayerController* Controller = GetController<ATerPlayerController>();
	if (!Controller || !Controller->IsLocalController() || !Suget || !PaintWidgetClass) return false;
	if (PaintWidget && PaintWidget->IsInViewport()) return true;
	PaintWidget = CreateWidget<UTerSugetPaintWidget>(Controller, PaintWidgetClass);
	if (!PaintWidget || !PaintWidget->InitializePainter(Suget))
	{
		if (PaintWidget) PaintWidget->ShutdownPainter();
		PaintWidget = nullptr;
		return false;
	}
	PaintWidget->AddToPlayerScreen(100);
	PaintWidget->ActivatePainterInput();
	return true;
#endif
}

void UTerSugetCustomizationComponent::CloseCustomization_Implementation()
{
	if (PaintWidget) PaintWidget->Close(false);
	PaintWidget = nullptr;
}

void UTerSugetCustomizationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseCustomization_Implementation();
	if (FeatureInput)
	{
		if (ATerPlayerController* Controller = GetController<ATerPlayerController>()) Controller->PopInputComponent(FeatureInput);
		FeatureInput->DestroyComponent();
		FeatureInput = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}
