#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "UI/TerUIActivatableWidget.h"
#include "TerRestMenuWidget.generated.h"

struct FTerCombatStateMessage;
struct FTerFeatureAccessChangedMessage;

USTRUCT(BlueprintType)
struct TERGAME_API FTerRestMenuEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Rest Menu")
	FText Label;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ter|Rest Menu", meta=(Categories="Ter.UI.Screen"))
	FGameplayTag Screen;
};

UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerRestMenuWidget : public UTerUIActivatableWidget
{
	GENERATED_BODY()

public:
	UTerRestMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual bool NativeOnHandleBackAction() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Rest Menu")
	TArray<FTerRestMenuEntry> Entries;

	UFUNCTION(BlueprintPure, Category="Ter|Rest Menu")
	bool CanOpenRestMenuEntry(FGameplayTag Screen) const;

	UFUNCTION(BlueprintCallable, Category="Ter|Rest Menu")
	bool TryOpenRestMenuEntry(FGameplayTag Screen);

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Rest Menu", meta=(DisplayName="Refresh Rest Menu Entries"))
	void BP_RefreshEntries();

private:
	void HandleFeatureAccessChanged(FGameplayTag Channel, const FTerFeatureAccessChangedMessage& Message);
	void HandleCombatStateChanged(FGameplayTag Channel, const FTerCombatStateMessage& Message);
	FGameplayMessageListenerHandle FeatureAccessListener;
	FGameplayMessageListenerHandle CombatStateListener;
};
