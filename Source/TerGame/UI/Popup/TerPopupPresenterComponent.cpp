#include "UI/Popup/TerPopupPresenterComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerTags.h"
#include "TerLogChannels.h"
#include "UI/Popup/TerPopupDialogWidget.h"
#include "UI/Subsystem/TerUIManagerSubsystem.h"
#include "UI/TerUITagList.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerPopupPresenterComponent)

namespace TerPopupPresenterComponentPrivate
{
	UTerUIManagerSubsystem* GetUIManager(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		if (!GameInstance)
		{
			return nullptr;
		}

		return GameInstance->GetSubsystem<UTerUIManagerSubsystem>();
	}

	FTerPopupResponseMessage MakeResponse(const FTerPopupPresentationMessage& Message)
	{
		FTerPopupResponseMessage Response;
		Response.PlayerController = Message.PlayerController;
		Response.SessionId = Message.SessionId;
		Response.RequestId = Message.RequestId;
		return Response;
	}
}

UTerPopupPresenterComponent::UTerPopupPresenterComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PopupExtensionTag = UITags::UI_Extension_Modal_Popup;
	PopupLayerTag = UITags::UI_Layer_Modal;
}

void UTerPopupPresenterComponent::BeginPlay()
{
	Super::BeginPlay();

	const APlayerController* Player = GetOwningPlayerController();
	if (!Player)
	{
		UE_LOG(LogTer, Warning, TEXT("Popup presenter '%s' needs a PlayerController owner."), *GetPathName());
		return;
	}

	// 팝업은 로컬 화면 전용이다. 원격 PC 사본은 요청을 받지 않는다.
	if (!Player->IsLocalController() || !UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}

	PresentationListener = UGameplayMessageSubsystem::Get(this).RegisterListener(
		TerPlayerTags::Message_Popup_Presentation,
		this,
		&ThisClass::HandlePresentation);
}

void UTerPopupPresenterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	PresentationListener.Unregister();

	// PC 종료 시 요청 쪽(UI Receiver)이 PC EndPlay로 직접 정리하므로 Closed를 보내지 않는다.
	TMap<FGuid, FTrackedPopup> Remaining = MoveTemp(TrackedPopups);
	TrackedPopups.Reset();
	for (const TPair<FGuid, FTrackedPopup>& Pair : Remaining)
	{
		UTerPopupDialogWidget* Popup = Pair.Value.Widget.Get();
		if (!Popup)
		{
			continue;
		}

		Popup->OnPopupDismissed.RemoveAll(this);
		ForgetExtensionWidget(Popup);
		Popup->CloseWithoutDismiss();
	}

	Super::EndPlay(EndPlayReason);
}

APlayerController* UTerPopupPresenterComponent::GetOwningPlayerController() const
{
	return Cast<APlayerController>(GetOwner());
}

void UTerPopupPresenterComponent::HandlePresentation(FGameplayTag Channel, const FTerPopupPresentationMessage& Message)
{
	const APlayerController* Player = GetOwningPlayerController();
	if (!Player || Message.PlayerController != Player)
	{
		return;
	}

	if (Message.bVisible)
	{
		ShowRequestedPopup(Message);
	}
	else
	{
		HideRequestedPopup(Message);
	}
}

void UTerPopupPresenterComponent::ShowRequestedPopup(const FTerPopupPresentationMessage& Message)
{
	if (TrackedPopups.Contains(Message.RequestId))
	{
		return;
	}

	UTerPopupDialogWidget* Popup = OpenPopupWidget(Message);
	if (!Popup)
	{
		UE_LOG(LogTer, Warning, TEXT("Popup '%s': no popup screen for extension '%s'; not acknowledging."),
			*Message.PopupId.ToString(),
			*PopupExtensionTag.ToString());
		return;
	}

	// 같은 Extension 화면이 이미 열려 있으면 Push가 그 화면을 돌려준다. 앞선 요청의 팝업을 가로채지 않는다.
	for (const TPair<FGuid, FTrackedPopup>& Pair : TrackedPopups)
	{
		if (Pair.Value.Widget.Get() == Popup)
		{
			UE_LOG(LogTer, Warning, TEXT("Popup '%s': another popup is open (request %s); not acknowledging."),
				*Message.PopupId.ToString(),
				*Pair.Key.ToString());
			return;
		}
	}

	FTrackedPopup Tracked;
	Tracked.Widget = Popup;
	Tracked.Response = TerPopupPresenterComponentPrivate::MakeResponse(Message);
	TrackedPopups.Add(Message.RequestId, Tracked);

	Popup->OnPopupDismissed.AddUObject(this, &ThisClass::HandlePopupDismissed);
	Popup->ShowPopup(Message.PopupId);

	// 요청 쪽은 표시 요청을 보내는 중에 온 응답만 인정한다.
	BroadcastResponse(TerPlayerTags::Message_Popup_Acknowledged, Tracked.Response);
}

void UTerPopupPresenterComponent::HideRequestedPopup(const FTerPopupPresentationMessage& Message)
{
	// 사용자가 이미 닫은 요청은 추적에서 빠져 있다. 요청 쪽 정리가 보내는 닫기 요청은 여기서 끝난다.
	FTrackedPopup Tracked;
	if (!TrackedPopups.RemoveAndCopyValue(Message.RequestId, Tracked))
	{
		return;
	}

	UTerPopupDialogWidget* Popup = Tracked.Widget.Get();
	if (!Popup)
	{
		return;
	}

	Popup->OnPopupDismissed.RemoveAll(this);
	ForgetExtensionWidget(Popup);
	Popup->CloseWithoutDismiss();
}

void UTerPopupPresenterComponent::HandlePopupDismissed(UTerPopupDialogWidget* Popup)
{
	FGuid DismissedRequestId;
	for (const TPair<FGuid, FTrackedPopup>& Pair : TrackedPopups)
	{
		if (Pair.Value.Widget.Get() == Popup)
		{
			DismissedRequestId = Pair.Key;
			break;
		}
	}

	FTrackedPopup Tracked;
	if (!DismissedRequestId.IsValid() || !TrackedPopups.RemoveAndCopyValue(DismissedRequestId, Tracked))
	{
		return;
	}

	Popup->OnPopupDismissed.RemoveAll(this);
	ForgetExtensionWidget(Popup);

	// Closed 처리 중 요청 쪽이 닫기 요청을 다시 보내도 추적에서 이미 빠져 있어 무시된다.
	BroadcastResponse(TerPlayerTags::Message_Popup_Closed, Tracked.Response);
}

UTerPopupDialogWidget* UTerPopupPresenterComponent::OpenPopupWidget(const FTerPopupPresentationMessage& Message)
{
	APlayerController* Player = GetOwningPlayerController();
	ULocalPlayer* LocalPlayer = Player ? Player->GetLocalPlayer() : nullptr;
	UTerUIManagerSubsystem* Manager = TerPopupPresenterComponentPrivate::GetUIManager(this);
	if (!LocalPlayer || !Manager)
	{
		return nullptr;
	}

	UTerUIActivatableWidget* Widget = Manager->PushExtensionWidgetForPlayer(LocalPlayer, PopupLayerTag, PopupExtensionTag);
	UTerPopupDialogWidget* Popup = Cast<UTerPopupDialogWidget>(Widget);
	if (Widget && !Popup)
	{
		UE_LOG(LogTer, Warning, TEXT("Popup extension '%s' opened '%s', which is not a UTerPopupDialogWidget."),
			*PopupExtensionTag.ToString(),
			*GetNameSafe(Widget->GetClass()));
		Manager->RemoveWidgetForPlayer(LocalPlayer, PopupLayerTag, Widget);
	}

	return Popup;
}

void UTerPopupPresenterComponent::ForgetExtensionWidget(UTerPopupDialogWidget* Popup) const
{
	if (UTerUIManagerSubsystem* Manager = TerPopupPresenterComponentPrivate::GetUIManager(this))
	{
		Manager->ForgetExtensionWidget(Popup);
	}
}

void UTerPopupPresenterComponent::BroadcastResponse(FGameplayTag Channel, const FTerPopupResponseMessage& Response) const
{
	if (!UGameplayMessageSubsystem::HasInstance(this))
	{
		return;
	}

	UGameplayMessageSubsystem::Get(this).BroadcastMessage(Channel, Response);
}
