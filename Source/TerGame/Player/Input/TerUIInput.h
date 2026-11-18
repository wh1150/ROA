#pragma once

#include "GameplayTagContainer.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Types/SlateEnums.h"
#include "TerUIInput.generated.h"

class UTerInputConfig;
struct FStreamableHandle;
class ULocalPlayer;
class UUserWidget;
struct FKey;

/**
 * Menu input lookups. A key counts as a menu action when the action's IA is mapped to it in UTerInputConfig::UIMappings;
 * the player's remap of a mappable key replaces that mapping's default key.
 */
namespace TerUIInput
{
	TERGAME_API bool IsActionKey(const ULocalPlayer* LocalPlayer, const FGameplayTag& ActionTag, const FKey& Key);
	TERGAME_API bool IsActionKey(const UUserWidget& Widget, const FGameplayTag& ActionTag, const FKey& Key);

	/** Menu direction of Key from the Navigate actions, or Invalid. */
	TERGAME_API EUINavigation GetDirection(const ULocalPlayer* LocalPlayer, const FKey& Key);
	TERGAME_API EUINavigation GetDirection(const UUserWidget& Widget, const FKey& Key);
}

/**
 * Holds the player input config for menu lookups and swaps Slate's navigation config for one whose direction,
 * accept and back keys come from the UI mapping contexts while a CommonUI menu has focus in the game viewport.
 */
UCLASS()
class TERGAME_API UTerUIInputSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	const UTerInputConfig* GetInputConfig() const { return InputConfig; }

private:
	void HandleInputConfigLoaded();
	TSharedPtr<FStreamableHandle> InputConfigLoadHandle;
	UPROPERTY(Transient)
	TObjectPtr<const UTerInputConfig> InputConfig;
};
