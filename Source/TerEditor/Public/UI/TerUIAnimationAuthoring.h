#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TerUIAnimationAuthoring.generated.h"

class UUserWidget;
class UWidget;
class UWidgetBlueprint;

UENUM(BlueprintType)
enum class ETerUIAnimKeyInterp : uint8
{
	Cubic,
	Linear,
	/** Holds the value until the next key (digital step). */
	Constant
};

USTRUCT(BlueprintType)
struct FTerUIAnimKey
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Key")
	float Time = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Key")
	float Value = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Key")
	ETerUIAnimKeyInterp Interp = ETerUIAnimKeyInterp::Cubic;
};

/**
 * Editor scripting helper that writes UMG Widget Animation tracks, so the shared UI skins can be authored from
 * scripts and then tuned by hand in the WBP Animation panel.
 */
UCLASS()
class TEREDITOR_API UTerUIAnimationAuthoring : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Creates the animation if needed and replaces the keys of one float property track.
	 * WidgetName None binds the widget itself (root binding); otherwise a widget in the blueprint's tree.
	 * The playback range grows to the last key. Compile the blueprint afterwards.
	 */
	UFUNCTION(BlueprintCallable, Category="Ter|UI Authoring")
	static bool SetFloatTrack(UWidgetBlueprint* Blueprint, FName AnimationName, FName WidgetName, FName PropertyName, const TArray<FTerUIAnimKey>& Keys);

	/** Gives an empty widget blueprint its root panel (new widget blueprints created from script have none). */
	UFUNCTION(BlueprintCallable, Category="Ter|UI Authoring")
	static bool SetRootWidget(UWidgetBlueprint* Blueprint, TSubclassOf<UWidget> WidgetClass, FName WidgetName);

	/** Puts Content in a named slot of a user widget placed in a widget blueprint's designer tree. */
	UFUNCTION(BlueprintCallable, Category="Ter|UI Authoring")
	static bool SetNamedSlotContent(UUserWidget* Widget, FName SlotName, UWidget* Content);

	/** Removes an animation from the blueprint (used before re-authoring it from scratch). */
	UFUNCTION(BlueprintCallable, Category="Ter|UI Authoring")
	static bool RemoveAnimation(UWidgetBlueprint* Blueprint, FName AnimationName);

	/** Removes animation bindings (and their tracks) to widgets no longer in the tree. Returns the number removed. */
	UFUNCTION(BlueprintCallable, Category="Ter|UI Authoring")
	static int32 RemoveMissingWidgetBindings(UWidgetBlueprint* Blueprint);
};
