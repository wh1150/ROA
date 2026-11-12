#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "Player/TerPopupObjectiveMessages.h"
#include "TerPopupPresenterComponent.generated.h"

class APlayerController;
class UTerPopupDialogWidget;

/**
 * PlayerController에 붙어 팝업 표시 요청(Message_Popup_Presentation)을 UI Extension 화면으로 연다.
 * 화면을 연 같은 콜백 안에서 Acknowledged를, 사용자가 닫으면 Closed를 보낸다. 요청 쪽 취소에는 Closed를 보내지 않는다.
 */
UCLASS(ClassGroup=(UI), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerPopupPresenterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTerPopupPresenterComponent();

	// --- 팝업 위젯 클래스를 등록한 UI Extension 태그. 위젯은 UTerPopupDialogWidget 파생이어야 한다.
	UPROPERTY(EditDefaultsOnly, Category="Ter|Popup")
	FGameplayTag PopupExtensionTag;

	UPROPERTY(EditDefaultsOnly, Category="Ter|Popup")
	FGameplayTag PopupLayerTag;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// --- 팝업 화면을 연다. 실패하면 nullptr이며 이때 Acknowledged를 보내지 않는다.
	virtual UTerPopupDialogWidget* OpenPopupWidget(const FTerPopupPresentationMessage& Message);

	APlayerController* GetOwningPlayerController() const;

private:
	struct FTrackedPopup
	{
		TWeakObjectPtr<UTerPopupDialogWidget> Widget;
		FTerPopupResponseMessage Response;
	};

	void HandlePresentation(FGameplayTag Channel, const FTerPopupPresentationMessage& Message);
	void ShowRequestedPopup(const FTerPopupPresentationMessage& Message);
	void HideRequestedPopup(const FTerPopupPresentationMessage& Message);
	void HandlePopupDismissed(UTerPopupDialogWidget* Popup);
	void ForgetExtensionWidget(UTerPopupDialogWidget* Popup) const;
	void BroadcastResponse(FGameplayTag Channel, const FTerPopupResponseMessage& Response) const;

	TMap<FGuid, FTrackedPopup> TrackedPopups;
	FGameplayMessageListenerHandle PresentationListener;
};
