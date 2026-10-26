#include "UI/Viewmodel/TerQuickBarViewModel.h"

#include "GameFramework/PlayerController.h"
#include "Items/QuickBar/TerQuickBarComponent.h"
#include "Items/TerItemTags.h"
#include "Player/TerPlayerState.h"

bool UTerQuickBarViewModel::StartListening(APlayerController* PlayerController, int32 SlotIndex)
{
    StopListening();
    ATerPlayerState* State = IsValid(PlayerController)
        ? Cast<ATerPlayerState>(PlayerController->PlayerState) : nullptr;
    if (!State || SlotIndex < 0 || SlotIndex >= UTerQuickBarComponent::NumSlots
        || !UGameplayMessageSubsystem::HasInstance(PlayerController))
    {
        return false;
    }
    OwnerController = PlayerController;
    SourcePlayerState = State;
    WatchedSlotIndex = SlotIndex;
    UGameplayMessageSubsystem& Router = UGameplayMessageSubsystem::Get(PlayerController);
    SlotListener = Router.RegisterListener(
        TerItemTags::Message_QuickBarChanged, this, &ThisClass::HandleSlotChanged);
    FTerQuickBarStateRequest Request;
    Request.PlayerController = PlayerController;
    Request.SlotIndex = SlotIndex;
    Router.BroadcastMessage(TerItemTags::Message_QuickBarStateRequest, Request);
    return true;
}

void UTerQuickBarViewModel::StopListening()
{
    SlotListener.Unregister();
    OwnerController.Reset();
    SourcePlayerState.Reset();
    WatchedSlotIndex = INDEX_NONE;
    UE_MVVM_SET_PROPERTY_VALUE(RemainingUses, 0);
}

void UTerQuickBarViewModel::HandleSlotChanged(
    FGameplayTag Channel, const FTerQuickBarChangedMessage& Message)
{
    const APlayerController* Controller = OwnerController.Get();
    if (Controller && SourcePlayerState.IsValid() && Controller->PlayerState == SourcePlayerState.Get()
        && Message.PlayerState == SourcePlayerState.Get() && Message.SlotIndex == WatchedSlotIndex)
    {
        UE_MVVM_SET_PROPERTY_VALUE(RemainingUses, FMath::Max(0, Message.RemainingUses));
    }
}

void UTerQuickBarViewModel::BeginDestroy()
{
    StopListening();
    Super::BeginDestroy();
}
