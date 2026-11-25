#pragma once

#include "CoreMinimal.h"
#include "Framework/Text/TextLayout.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerRestMenuWidget.generated.h"

class UDynamicEntryBox;
class UTerKeyHintWidget;
class UTerMenuTabWidget;
class UWidgetAnimation;
struct FTerCombatStateMessage;
struct FTerFeatureAccessChangedMessage;
struct FTerUIGuideChangedMessage;

USTRUCT(BlueprintType)
struct TERGAME_API FTerRestMenuEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Rest Menu")
	FText Label;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Rest Menu", meta=(Categories="Ter.UI.Screen"))
	FGameplayTag Screen;
};

/** Rest menu screen. Rows come from Entries (one button per entry in EntryBox); layout and styles live in the WBP. */
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerRestMenuWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()

public:
	UTerRestMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual bool NativeOnHandleBackAction() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Rest Menu")
	TArray<FTerRestMenuEntry> Entries;

	/** Row label alignment (the main menu centers its tab labels). */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Rest Menu")
	TEnumAsByte<ETextJustify::Type> EntryLabelJustification = ETextJustify::Center;

	UFUNCTION(BlueprintPure, Category="Ter|Rest Menu")
	bool CanOpenRestMenuEntry(FGameplayTag Screen) const;

	UFUNCTION(BlueprintCallable, Category="Ter|Rest Menu")
	bool TryOpenRestMenuEntry(FGameplayTag Screen);

	/** Extra WBP presentation after the rows' enabled state was refreshed. */
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Rest Menu", meta=(DisplayName="Refresh Rest Menu Entries"))
	void BP_RefreshEntries();

	/** One row per Entries element; the entry class (a UTerMenuTabWidget WBP, same as the main menu buttons) is set in the WBP. */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UDynamicEntryBox> EntryBox;

	/** Footer Back hint; a click takes the same path as the Back key. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTerKeyHintWidget> BackHint;

	/** Optional appear animation, played each time the menu is constructed (each push). */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> MenuAppear;

private:
	void RefreshEntries();

	void HandleEntryClicked(UTerMenuTabWidget* Tab);

	UFUNCTION()
	void HandleBackHintClicked();

	/** Same order as Entries. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerMenuTabWidget>> EntryTabs;

	void HandleFeatureAccessChanged(FGameplayTag Channel, const FTerFeatureAccessChangedMessage& Message);
	void HandleCombatStateChanged(FGameplayTag Channel, const FTerCombatStateMessage& Message);
	void HandleGuideChanged(FGameplayTag Channel, const FTerUIGuideChangedMessage& Message);
	FGameplayMessageListenerHandle FeatureAccessListener;
	FGameplayMessageListenerHandle CombatStateListener;
	FGameplayMessageListenerHandle GuideListener;
};
