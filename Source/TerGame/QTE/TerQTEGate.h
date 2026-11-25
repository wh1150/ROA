#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "InputCoreTypes.h"
#include "QTE/TerQTETypes.h"
#include "UObject/Object.h"
#include "TerQTEGate.generated.h"

class AActor;
class APawn;
class APlayerController;
class UAbilitySystemComponent;
class UAnimInstance;
class UAnimMontage;
class UTerPlayerAbilitySystemComponent;
class UTerQTEPromptWidget;
class UInputComponent;

/** Inputs of one QTE gate activation. Pointers are only read during Start. */
struct TERGAME_API FTerQTEGateParams
{
	/** Player whose ability system must gain InputTag (e.g. an ability's activation-owned state tag). */
	APawn* Player = nullptr;
	FGameplayTag InputTag;
	/** When set, this physical key completes the gate instead of the normal action binding. */
	FKey InputKey;
	/** UI-owned prompt content; None still publishes show/hide so a generic prompt can be used. */
	FName PromptId;
	/** Optional existing prompt asset for game modes that do not create the shared HUD. */
	TSubclassOf<UTerQTEPromptWidget> PromptWidgetClass;
	/** Characters whose current montage is paused for the duration, so slow motion alone cannot advance them. */
	TArray<AActor*> FreezeActors;
	float TimeMultiplier = 0.01f;
	/** A moving QTE can keep normal gameplay time and leave all montages running. */
	bool bAffectTime = true;
	/** Above gameplay slow motion (just dodge, perfect guard) so the gate wins while it is active. */
	int32 Priority = 1000;
};

/**
 * Reusable "stop time until the right input" unit (D122). It owns only its own slow-motion handle,
 * the montages it paused and its prompt; success and retry policy belong to the caller.
 * Input completes the gate after time is restored in the same frame. Cancel restores without the callback.
 */
UCLASS()
class TERGAME_API UTerQTEGate : public UObject
{
	GENERATED_BODY()

public:
	/** Returns false without side effects when the player, its ability system, the tag or the world is unusable. */
	bool Start(const FTerQTEGateParams& Params, FSimpleDelegate OnInput);
	void Cancel();
	/** Forward a fresh raw button press when its normal gameplay ability is blocked. */
	void SubmitInput(FGameplayTag Tag);
	bool IsActive() const;
	FGuid GetGateId() const;
	virtual void BeginDestroy() override;

private:
	struct FFrozenMontage
	{
		TWeakObjectPtr<UAnimInstance> AnimInstance;
		TWeakObjectPtr<UAnimMontage> Montage;
		int32 InstanceId = INDEX_NONE;
	};

	void HandleInputTagChanged(const FGameplayTag Tag, int32 NewCount);
	void HandleKeyPressed();
	void Restore(ETerQTEPromptEndReason Reason, bool bPublishPrompt);
	void PublishPrompt(bool bVisible, ETerQTEPromptEndReason Reason) const;

	TWeakObjectPtr<UWorld> GateWorld;
	TWeakObjectPtr<UAbilitySystemComponent> PlayerASC;
	TWeakObjectPtr<UTerPlayerAbilitySystemComponent> RawInputASC;
	FGameplayTag RawInputTag;
	FDelegateHandle RawInputHandle;
	UPROPERTY(Transient)
	TObjectPtr<UTerQTEPromptWidget> OwnedPrompt;
	UPROPERTY(Transient)
	TObjectPtr<UInputComponent> KeyInput;
	TWeakObjectPtr<APlayerController> PromptPlayer;
	TArray<FFrozenMontage> FrozenMontages;
	FGameplayTag InputTag;
	FName PromptId;
	FGuid GateId;
	FGuid SlowMotionHandle;
	FDelegateHandle InputTagHandle;
	FSimpleDelegate OnInputDelegate;
	bool bActive = false;
};
