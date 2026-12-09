#pragma once

#include "CommonUserWidget.h"
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TerUIRootLayout.generated.h"

class UCommonActivatableWidgetContainerBase;
class UOverlay;
class UTerUIManagerSubsystem;

UCLASS(Abstract, Blueprintable)
class TERUI_API UTerUIRootLayout : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	UTerUIRootLayout(const FObjectInitializer& ObjectInitializer);

	UFUNCTION(BlueprintCallable, Category="Ter|UI")
	void RegisterLayer(FGameplayTag LayerTag, UCommonActivatableWidgetContainerBase* LayerWidget);

	UFUNCTION(BlueprintCallable, Category="Ter|UI")
	void UnregisterLayer(FGameplayTag LayerTag);

	// --- 이미 생성된 표시 위젯의 배치는 BP가 담당한다. 레이어별 컨테이너와 정렬은 Designer에서 구성한다.
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|UI")
	void AttachLayerWidget(FGameplayTag LayerTag, UUserWidget* Widget);

	// 태그에 대응하는 레이어 위젯(Stack)을 반환하는 유틸리티
	virtual UCommonActivatableWidgetContainerBase* GetLayerWidget(FGameplayTag LayerTag) const;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetContainerBase> HUDLayer;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetContainerBase> MenuLayer;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetContainerBase> ModalLayer;

	// --- AttachLayerWidget가 HUD 레이어 태그 위젯(타겟 부위 패널 등)을 붙이는 컨테이너. HUD 숨김을 HUDLayer와 함께 적용한다.
	UPROPERTY(BlueprintReadOnly, Category="Ter|UI", meta = (BindWidgetOptional))
	TObjectPtr<UOverlay> HUDWidgets;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD Visibility", meta=(ClampMin="0.0"))
	float HUDVisibilityFadeDuration = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="HUD Visibility", meta=(ClampMin="1.0"))
	float HUDVisibilityFadeExponent = 2.f;

private:
	void HandleGameplayHUDVisibilityChanged(bool bVisible);
	void ApplyGameplayHUDVisibility(bool bVisible, bool bAnimate);
	void SetHUDOpacity(float Opacity);
	void SetHUDShown(bool bShown);

	TWeakObjectPtr<UTerUIManagerSubsystem> HUDVisibilityManager;
	FDelegateHandle HUDVisibilityChangedHandle;
	ESlateVisibility ShownHUDVisibility = ESlateVisibility::SelfHitTestInvisible;
	ESlateVisibility ShownHUDWidgetsVisibility = ESlateVisibility::SelfHitTestInvisible;
	float HUDVisibilityFadeStartOpacity = 1.f;
	float HUDVisibilityFadeTargetOpacity = 1.f;
	float HUDVisibilityFadeElapsedTime = 0.f;
	bool bHUDVisibilityFadeActive = false;

	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<UCommonActivatableWidgetContainerBase>> Layers;
};
