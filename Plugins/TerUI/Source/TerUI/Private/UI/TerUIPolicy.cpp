// Source/NetKarmaGame/UI/UIPolicy.cpp
#include "UI/TerUIPolicy.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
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
	if (GetRootLayout(LocalPlayer))
	{
		return true;
	}

	const TSubclassOf<UTerUIRootLayout> LoadedClass = GetLayoutClass().Get();
	if (!LoadedClass)
	{
		return false;
	}

	UTerUIRootLayout* NewRootLayout = CreateWidget<UTerUIRootLayout>(LocalPlayer->GetWorld(), LoadedClass);
	if (!NewRootLayout)
	{
		return false;
	}

	NewRootLayout->SetOwningLocalPlayer(LocalPlayer);
	const UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
	const bool bUseFullViewport = GameInstance && GameInstance->GetNumLocalPlayers() == 1;
	if (bUseFullViewport)
	{
		// --- 공용 UI는 카메라의 레터박스와 독립적으로 전체 화면을 사용한다.
		NewRootLayout->AddToViewport();
	}
	else if (!NewRootLayout->AddToPlayerScreen())
	{
		return false;
	}
	FTerRootLayoutInfo& LayoutInfo = RootLayouts.AddDefaulted_GetRef();
	LayoutInfo.LocalPlayer = LocalPlayer;
	LayoutInfo.RootLayout = NewRootLayout;
	if (!RootLayoutInstance)
	{
		OwningLocalPlayer = LocalPlayer;
		RootLayoutInstance = NewRootLayout;
	}
	return true;
}

UTerUIRootLayout* UTerUIPolicy::GetRootLayout(ULocalPlayer* LocalPlayer) const
{
	if (!LocalPlayer)
	{
		return nullptr;
	}
	if (const FTerRootLayoutInfo* LayoutInfo = RootLayouts.FindByPredicate(
		[LocalPlayer](const FTerRootLayoutInfo& Entry)
		{
			return Entry.LocalPlayer == LocalPlayer;
		}))
	{
		return LayoutInfo->RootLayout;
	}
	return OwningLocalPlayer == LocalPlayer ? RootLayoutInstance : nullptr;
}

UTerUIActivatableWidget* UTerUIPolicy::PushWidgetToLayer(
	FGameplayTag LayerTag,
	TSubclassOf<UTerUIActivatableWidget> WidgetClass)
{
	if (!WidgetClass)
	{
		return nullptr;
	}

	if (UCommonActivatableWidgetContainerBase* TargetLayer = RootLayoutInstance
		? RootLayoutInstance->GetLayerWidget(LayerTag)
		: nullptr)
	{
		return TargetLayer->AddWidget<UTerUIActivatableWidget>(WidgetClass);
	}

	return nullptr;
}

UTerUIActivatableWidget* UTerUIPolicy::PushWidgetToLayerForPlayer(
	ULocalPlayer* LocalPlayer,
	FGameplayTag LayerTag,
	TSubclassOf<UTerUIActivatableWidget> WidgetClass)
{
	UTerUIRootLayout* RootLayout = GetRootLayout(LocalPlayer);
	if (!RootLayout || !WidgetClass)
	{
		return nullptr;
	}

	if (UCommonActivatableWidgetContainerBase* TargetLayer = RootLayout->GetLayerWidget(LayerTag))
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

void UTerUIPolicy::RemoveWidgetFromLayerForPlayer(
	ULocalPlayer* LocalPlayer,
	FGameplayTag LayerTag,
	UTerUIActivatableWidget* Widget,
	bool bInstant)
{
	UTerUIRootLayout* RootLayout = GetRootLayout(LocalPlayer);
	if (!RootLayout || !Widget)
	{
		return;
	}
	if (UCommonActivatableWidgetContainerBase* TargetLayer = RootLayout->GetLayerWidget(LayerTag))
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

void UTerUIPolicy::ClearLayerForPlayer(ULocalPlayer* LocalPlayer, FGameplayTag LayerTag)
{
	if (UTerUIRootLayout* RootLayout = GetRootLayout(LocalPlayer))
	{
		if (UCommonActivatableWidgetContainerBase* TargetLayer = RootLayout->GetLayerWidget(LayerTag))
		{
			TargetLayer->ClearWidgets();
		}
	}
}

void UTerUIPolicy::DestroyLayout(ULocalPlayer* LocalPlayer)
{
	if (!LocalPlayer)
	{
		return;
	}

	RootLayouts.RemoveAllSwap([LocalPlayer](const FTerRootLayoutInfo& Entry)
	{
		if (Entry.LocalPlayer != LocalPlayer)
		{
			return false;
		}
		if (Entry.RootLayout)
		{
			Entry.RootLayout->RemoveFromParent();
		}
		return true;
	});

	if (OwningLocalPlayer == LocalPlayer)
	{
		OwningLocalPlayer = nullptr;
		RootLayoutInstance = nullptr;
		if (!RootLayouts.IsEmpty())
		{
			OwningLocalPlayer = RootLayouts[0].LocalPlayer;
			RootLayoutInstance = RootLayouts[0].RootLayout;
		}
	}
}

void UTerUIPolicy::DestroyLayout()
{
	const bool bPrimaryLayoutTracked = RootLayouts.ContainsByPredicate(
		[this](const FTerRootLayoutInfo& Entry)
		{
			return Entry.RootLayout == RootLayoutInstance;
		});
	for (FTerRootLayoutInfo& LayoutInfo : RootLayouts)
	{
		if (LayoutInfo.RootLayout)
		{
			LayoutInfo.RootLayout->RemoveFromParent();
		}
	}
	RootLayouts.Reset();
	if (RootLayoutInstance && !bPrimaryLayoutTracked)
	{
		RootLayoutInstance->RemoveFromParent();
	}
	RootLayoutInstance = nullptr;
	OwningLocalPlayer = nullptr;
}
