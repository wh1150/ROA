#pragma once

#include "GameFramework/GameplayMessageSubsystem.h"
#include "MVVMViewModelBase.h"
#include "Player/TerPopupObjectiveMessages.h"
#include "TerObjectiveViewModel.generated.h"

/** Player snapshots include layer, session and nested progress; RequestId identifies a publication. */
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerObjectiveViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="Objective")
	bool StartListening(APlayerController* PlayerController);

	UFUNCTION(BlueprintCallable, Category="Objective")
	void StopListening();

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Objective")
	TArray<FTerObjectiveChangedMessage> Objectives;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Objective")
	TArray<FTerObjectiveMarker> Markers;

protected:
	virtual void BeginDestroy() override;

private:
	void HandleChanged(FGameplayTag Channel, const FTerObjectiveChangedMessage& Message);
	TWeakObjectPtr<APlayerController> Player;
	FGameplayMessageListenerHandle ChangedListener;
};
