#pragma once

#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TerInputConfig.generated.h"

class UInputAction;
class UInputMappingContext;

USTRUCT(BlueprintType)
struct FTerInputMappingContextAndPriority
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Input")
	TObjectPtr<const UInputMappingContext> InputMapping = nullptr;

	/** Higher priority mappings are evaluated first. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Input")
	int32 Priority = 0;
};

USTRUCT(BlueprintType)
struct FTerInputAction
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Input")
	TObjectPtr<const UInputAction> InputAction = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Input", meta=(Categories="Ter.Player.Input"))
	FGameplayTag InputTag;
};

/**
 * Player input setup read by ATerPlayerController.
 * Mappings are added on possession and removed on unpossession; ability actions are bound once.
 */
UCLASS(BlueprintType, Const)
class TERGAME_API UTerInputConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Input", meta=(TitleProperty="InputMapping"))
	TArray<FTerInputMappingContextAndPriority> DefaultMappings;

	/** Started sends a press, Completed and Canceled send a release to the spec carrying InputTag. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Input", meta=(TitleProperty="InputTag"))
	TArray<FTerInputAction> AbilityInputActions;

	/** Actions the PlayerController binds by tag: native handlers or look values for the pawn's lock-on component. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Input", meta=(TitleProperty="InputTag"))
	TArray<FTerInputAction> NativeInputActions;
};
