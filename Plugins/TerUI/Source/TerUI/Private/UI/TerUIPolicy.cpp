// Source/NetKarmaGame/UI/UIPolicy.cpp
#include "UI/TerUIPolicy.h"
#include "UI/TerUIActivatableWidget.h"
#include "UI/TerUIRootLayout.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

UTerUIPolicy::UTerUIPolicy(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSoftClassPtr<UTerUIRootLayout> UTerUIPolicy::GetLayoutClass() const
{
	return LayoutClass;
}

bool UTerUIPolicy::CreateLayout(ULocalPlayer* LocalPlayer)
{
	if (!LocalPlayer || !LocalPlayer->ViewportClient)
	{
		return false;
	}

	const TSubclassOf<UTerUIRootLayout> LoadedClass = GetLayoutClass().Get();
	if (!LoadedClass)
	{
		return false;
	}

	OwningLocalPlayer = LocalPlayer;
	RootLayoutInstance = CreateWidget<UTerUIRootLayout>(LocalPlayer->GetWorld(), LoadedClass);
	if (!RootLayoutInstance)
	{
		return false;
	}

	RootLayoutInstance->AddToPlayerScreen();
	return true;
}

UTerUIActivatableWidget* UTerUIPolicy::PushWidgetToLayer(
	FGameplayTag LayerTag,
	TSubclassOf<UTerUIActivatableWidget> WidgetClass)
{
	if (!RootLayoutInstance || !WidgetClass)
	{
		return nullptr;
	}

	if (UCommonActivatableWidgetContainerBase* TargetLayer = RootLayoutInstance->GetLayerWidget(LayerTag))
	{
		return TargetLayer->AddWidget<UTerUIActivatableWidget>(WidgetClass);
	}

	return nullptr;
}

void UTerUIPolicy::RemoveWidgetFromLayer(FGameplayTag LayerTag, UTerUIActivatableWidget* Widget, bool bInstant)
{
	if (!RootLayoutInstance || !Widget)
	{
		return;
	}

	if (UCommonActivatableWidgetContainerBase* TargetLayer = RootLayoutInstance->GetLayerWidget(LayerTag))
	{
		const float Duration = TargetLayer->GetTransitionDuration();
		if (bInstant) { TargetLayer->SetTransitionDuration(0.f); }
		TargetLayer->RemoveWidget(*Widget);
		if (bInstant) { TargetLayer->SetTransitionDuration(Duration); }
	}
}

void UTerUIPolicy::ClearLayer(FGameplayTag LayerTag)
{
	if (!RootLayoutInstance)
	{
		return;
	}

	if (UCommonActivatableWidgetContainerBase* TargetLayer = RootLayoutInstance->GetLayerWidget(LayerTag))
	{
		TargetLayer->ClearWidgets();
	}
}

void UTerUIPolicy::DestroyLayout()
{
	if (RootLayoutInstance)
	{
		RootLayoutInstance->RemoveFromParent();
		RootLayoutInstance = nullptr;
	}

	OwningLocalPlayer = nullptr;
}
