// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerPauseMenuWidget.generated.h"

class UButton;
class UTextBlock;
class UTerKeyHintWidget;
class UTerMenuTabWidget;
class UTerSystemMenuWidget;
struct FTerCombatStateMessage;
struct FTerFeatureAccessChangedMessage;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerPauseMenuClosed);

/**
 * In-game selection panel (ESC) hosted by the TerUI menu layer: Inventory and System settings.
 * Back steps: dropdown/popup -> options -> system settings -> this panel -> game.
 */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerPauseMenuWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()

public:
	UTerPauseMenuWidget(const FObjectInitializer& ObjectInitializer);

	/** Closes the panel and every screen opened from it. */
	UFUNCTION(BlueprintCallable, Category="Ter|Pause")
	void CloseMenu();

	UPROPERTY(BlueprintAssignable, Category="Ter|Pause")
	FTerPauseMenuClosed OnClosed;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Pause")
	TSubclassOf<UTerSystemMenuWidget> SystemMenuClass;

	// --- Experience의 Extension 데이터에 등록된 외형 화면 태그(2026-11-25). 위젯 클래스(WBP_AppearanceScreen)는 데이터에서 지정한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Pause|Appearance",
		meta=(Categories="Ter.UI.Extension"))
	FGameplayTag AppearanceExtensionTag;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnFocusReceived(const FGeometry& Geometry, const FFocusEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual bool NativeOnHandleBackAction() override;

	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerMenuTabWidget> InventoryButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTerMenuTabWidget> SystemButton;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTerMenuTabWidget> SkillButton;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTerMenuTabWidget> AppearanceButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTerKeyHintWidget> BackHint;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTerKeyHintWidget> ConfirmHint;

private:
	UFUNCTION()
	void HandleBackHintClicked();

	UFUNCTION()
	void HandleKeyHintConfirm();
	UFUNCTION() void OpenInventory();
	UFUNCTION() void OpenSkillScreen();
	UFUNCTION() void OpenAppearanceScreen();
	UFUNCTION() void OpenSystemMenu();
	UFUNCTION() void HandleSystemMenuClosed();

	void OpenMenuScreen(FGameplayTag Screen);
	void RefreshMenuTabs();
	void HandleFeatureAccessChanged(FGameplayTag Channel, const FTerFeatureAccessChangedMessage& Message);
	void HandleCombatStateChanged(FGameplayTag Channel, const FTerCombatStateMessage& Message);

	UPROPERTY(Transient) TObjectPtr<UTerSystemMenuWidget> SystemMenu;
	FGameplayMessageListenerHandle FeatureAccessListener;
	FGameplayMessageListenerHandle CombatStateListener;
	bool bClosing = false;
};
