#pragma once

#include "MVVMViewModelBase.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Interaction/TerInteractionTypes.h"
#include "TerInteractionViewModel.generated.h"

// --- 대상 하나의 표시 데이터. 게임플레이 판정은 상호작용 컴포넌트가 소유한다.
UCLASS(BlueprintType)
class TERGAME_API UTerInteractionTargetViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Interaction")
	TWeakObjectPtr<AActor> Target;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Interaction")
	FText Prompt;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Interaction")
	FText ActionText;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Interaction")
	FText Description;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Interaction")
	bool bCanInteract = false;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Interaction")
	bool bSelected = false;

	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Interaction")
	bool bNearby = true;

	void Update(const FTerInteractionPromptEntry& Entry);
	void Leave();
};

// --- 소유 플레이어의 라우터 메시지를 대상별 ViewModel 목록으로 변환한다.
UCLASS(BlueprintType)
class TERGAME_API UTerInteractionViewModel : public UMVVMViewModelBase
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Interaction")
	TArray<UTerInteractionTargetViewModel*> Targets;

	// --- 라우터에서 전달된 표시 제한. 대상 목록을 제거하지 않고 전체 안내를 숨긴다.
	UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Interaction")
	bool bPresentationSuppressed = false;

	bool StartListening(APlayerController* PlayerController);
	void StopListening();
	virtual void BeginDestroy() override;

private:
	void HandlePrompt(FGameplayTag Channel, const FTerInteractionPromptMessage& Message);
	void RequestSnapshot();
	UFUNCTION()
	void HandlePawnChanged(APawn* OldPawn, APawn* NewPawn);

	TWeakObjectPtr<APlayerController> OwnerController;
	FGameplayMessageListenerHandle Listener;
};
