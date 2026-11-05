// Source/NetKarmaGame/UI/UIHUDLayout.cpp
#include "UI/TerUIRootLayout.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "Widgets/CommonActivatableWidgetContainer.h"
#include "UI/TerUITagList.h"

UTerUIRootLayout::UTerUIRootLayout(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UTerUIRootLayout::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	RegisterLayer(UITags::UI_Layer_HUD, HUDLayer);
	RegisterLayer(UITags::UI_Layer_Menu, MenuLayer);
	RegisterLayer(UITags::UI_Layer_Modal, ModalLayer);
}

void UTerUIRootLayout::NativeConstruct()
{
	Super::NativeConstruct();

	if (HUDLayer)
	{
		const ESlateVisibility InitialVisibility = HUDLayer->GetVisibility();
		if (InitialVisibility != ESlateVisibility::Collapsed && InitialVisibility != ESlateVisibility::Hidden)
		{
			ShownHUDVisibility = InitialVisibility;
		}
		HUDLayer->SetRenderOpacity(1.f);
	}

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UTerUIManagerSubsystem* Manager =
			GameInstance->GetSubsystem<UTerUIManagerSubsystem>())
		{
			HUDVisibilityManager = Manager;
			HUDVisibilityChangedHandle = Manager->OnGameplayHUDVisibilityChanged().AddUObject(
				this,
				&ThisClass::HandleGameplayHUDVisibilityChanged);
			ApplyGameplayHUDVisibility(Manager->IsGameplayHUDVisible(), false);
		}
	}
}

void UTerUIRootLayout::NativeDestruct()
{
	if (HUDVisibilityManager.IsValid() && HUDVisibilityChangedHandle.IsValid())
	{
		HUDVisibilityManager->OnGameplayHUDVisibilityChanged().Remove(HUDVisibilityChangedHandle);
	}
	HUDVisibilityManager.Reset();
	HUDVisibilityChangedHandle.Reset();
	bHUDVisibilityFadeActive = false;

	Super::NativeDestruct();
}

void UTerUIRootLayout::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bHUDVisibilityFadeActive || !HUDLayer) return;

	HUDVisibilityFadeElapsedTime += GetWorld() && !GetWorld()->IsPaused()
		? FMath::Max(0.f, GetWorld()->GetDeltaSeconds()) : 0.f;
	const float Alpha = HUDVisibilityFadeDuration > 0.f
		? FMath::Clamp(HUDVisibilityFadeElapsedTime / HUDVisibilityFadeDuration, 0.f, 1.f)
		: 1.f;
	const float Opacity = FMath::InterpEaseInOut(
		HUDVisibilityFadeStartOpacity,
		HUDVisibilityFadeTargetOpacity,
		Alpha,
		HUDVisibilityFadeExponent);
	HUDLayer->SetRenderOpacity(Opacity);

	if (Alpha < 1.f) return;

	bHUDVisibilityFadeActive = false;
	HUDLayer->SetRenderOpacity(HUDVisibilityFadeTargetOpacity);
	if (HUDVisibilityFadeTargetOpacity <= 0.f)
	{
		HUDLayer->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UTerUIRootLayout::HandleGameplayHUDVisibilityChanged(bool bVisible)
{
	const UTerUIManagerSubsystem* Manager = HUDVisibilityManager.Get();
	ApplyGameplayHUDVisibility(bVisible, !Manager || !Manager->IsGameplayHUDSuppressed());
}

void UTerUIRootLayout::ApplyGameplayHUDVisibility(bool bVisible, bool bAnimate)
{

	if (!HUDLayer) return;

	if (bVisible)
	{
		HUDLayer->SetVisibility(ShownHUDVisibility);
	}

	HUDVisibilityFadeStartOpacity = HUDLayer->GetRenderOpacity();
	HUDVisibilityFadeTargetOpacity = bVisible ? 1.f : 0.f;
	HUDVisibilityFadeElapsedTime = 0.f;

	if (!bAnimate
		|| HUDVisibilityFadeDuration <= 0.f
		|| FMath::IsNearlyEqual(HUDVisibilityFadeStartOpacity, HUDVisibilityFadeTargetOpacity))
	{
		bHUDVisibilityFadeActive = false;
		HUDLayer->SetRenderOpacity(HUDVisibilityFadeTargetOpacity);
		if (!bVisible)
		{
			HUDLayer->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	bHUDVisibilityFadeActive = true;
}

UCommonActivatableWidgetContainerBase* UTerUIRootLayout::GetLayerWidget(FGameplayTag LayerTag) const
{
	if (const TObjectPtr<UCommonActivatableWidgetContainerBase>* ExactLayer = Layers.Find(LayerTag))
	{
		return ExactLayer->Get();
	}
	// Preserve authored Blueprint layouts whose BindWidget fields become available
	// after NativeOnInitialized, while allowing additional layers to be registered.
	if (HUDLayer && LayerTag.MatchesTag(UITags::UI_Layer_HUD)) return HUDLayer;
	if (MenuLayer && LayerTag.MatchesTag(UITags::UI_Layer_Menu)) return MenuLayer;
	if (ModalLayer && LayerTag.MatchesTag(UITags::UI_Layer_Modal)) return ModalLayer;

	UCommonActivatableWidgetContainerBase* BestMatch = nullptr;
	int32 BestMatchLength = INDEX_NONE;
	for (const TPair<FGameplayTag, TObjectPtr<UCommonActivatableWidgetContainerBase>>& Pair : Layers)
	{
		if (Pair.Value && LayerTag.MatchesTag(Pair.Key))
		{
			const int32 MatchLength = Pair.Key.ToString().Len();
			if (MatchLength > BestMatchLength)
			{
				BestMatch = Pair.Value;
				BestMatchLength = MatchLength;
			}
		}
	}
	return BestMatch;
}

void UTerUIRootLayout::RegisterLayer(
	FGameplayTag LayerTag,
	UCommonActivatableWidgetContainerBase* LayerWidget)
{
	if (LayerTag.IsValid() && LayerWidget)
	{
		Layers.Add(LayerTag, LayerWidget);
	}
}

void UTerUIRootLayout::UnregisterLayer(FGameplayTag LayerTag)
{
	Layers.Remove(LayerTag);
}
