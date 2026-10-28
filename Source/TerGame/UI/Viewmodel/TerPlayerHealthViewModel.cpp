#include "UI/Viewmodel/TerPlayerHealthViewModel.h"

#include "GameFramework/PlayerController.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerUIMessages.h"

bool UTerPlayerHealthViewModel::StartListening(APlayerController* PlayerController)
{
    if (!IsValid(PlayerController) || !UGameplayMessageSubsystem::HasInstance(PlayerController))
    {
        StopListening();
        return false;
    }
    if (OwnerController == PlayerController && HealthListener.IsValid() && DashListener.IsValid()) return true;
    StopListening();
    OwnerController = PlayerController;
    UGameplayMessageSubsystem& Router = UGameplayMessageSubsystem::Get(PlayerController);
    HealthListener = Router.RegisterListener(
        TerPlayerTags::UI_Health_Changed, this, &ThisClass::HandleHealthChanged);
    DashListener = Router.RegisterListener(
        TerPlayerTags::UI_Dash_Changed, this, &ThisClass::HandleDashChanged);
    FTerPlayerUIHealthRequest Request;
    Request.PlayerController = PlayerController;
    Router.BroadcastMessage(TerPlayerTags::UI_Health_Request, Request);
    FTerPlayerUIDashRequest DashRequest;
    DashRequest.PlayerController = PlayerController;
    Router.BroadcastMessage(TerPlayerTags::UI_Dash_Request, DashRequest);
    return true;
}

void UTerPlayerHealthViewModel::StopListening()
{
    HealthListener.Unregister();
    DashListener.Unregister();
    OwnerController.Reset();
    SetHealth(0.0f, 1.0f);
    SetRegenerativeArmor(0.0f, 0.0f);
    SetDashCharges(0, 0);
    UE_MVVM_SET_PROPERTY_VALUE(bCanDash, false);
}

FText UTerPlayerHealthViewModel::GetHPText() const
{
    return FText::Format(NSLOCTEXT("TerPlayerHealth", "Health", "{0} / {1}"),
        FText::AsNumber(HP), FText::AsNumber(MaxHP));
}

void UTerPlayerHealthViewModel::HandleHealthChanged(
    FGameplayTag Channel, const FTerPlayerUIHealthMessage& Message)
{
    const APlayerController* Controller = OwnerController.Get();
    if (Controller && Message.PlayerState && Controller->PlayerState == Message.PlayerState)
    {
        SetHealth(Message.HP, Message.MaxHP);
        SetRegenerativeArmor(Message.RegenerativeArmor, Message.MaxRegenerativeArmor);
    }
}

void UTerPlayerHealthViewModel::SetHealth(float NewHP, float NewMaxHP)
{
    const float SafeMax = FMath::IsFinite(NewMaxHP) ? FMath::Max(1.0f, NewMaxHP) : 1.0f;
    const float SafeHP = FMath::IsFinite(NewHP) ? FMath::Clamp(NewHP, 0.0f, SafeMax) : 0.0f;
    const bool bChanged = HP != SafeHP || MaxHP != SafeMax;
    UE_MVVM_SET_PROPERTY_VALUE(MaxHP, SafeMax);
    UE_MVVM_SET_PROPERTY_VALUE(HP, SafeHP);
    UE_MVVM_SET_PROPERTY_VALUE(HPPercent, SafeHP / SafeMax);
    if (bChanged) UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetHPText);
}

void UTerPlayerHealthViewModel::HandleDashChanged(
    FGameplayTag Channel, const FTerPlayerUIDashMessage& Message)
{
    const APlayerController* Controller = OwnerController.Get();
    if (Controller && Message.Pawn && Controller->GetPawn() == Message.Pawn)
    {
        SetDashCharges(Message.Charges, Message.MaxCharges);
        UE_MVVM_SET_PROPERTY_VALUE(bCanDash, Message.bCanDash);
    }
}

void UTerPlayerHealthViewModel::SetDashCharges(int32 Charges, int32 Maximum)
{
    const int32 SafeMax = FMath::Max(0, Maximum);
    const int32 SafeCharges = FMath::Clamp(Charges, 0, SafeMax);
    UE_MVVM_SET_PROPERTY_VALUE(MaxDashCharges, SafeMax);
    UE_MVVM_SET_PROPERTY_VALUE(DashCharges, SafeCharges);
    UE_MVVM_SET_PROPERTY_VALUE(DashPercent, SafeMax > 0 ? float(SafeCharges) / SafeMax : 0.0f);
}

void UTerPlayerHealthViewModel::SetRegenerativeArmor(float NewArmor, float NewMaxArmor)
{
    const float SafeMax = FMath::IsFinite(NewMaxArmor) ? FMath::Max(0.0f, NewMaxArmor) : 0.0f;
    const float SafeArmor = FMath::IsFinite(NewArmor) ? FMath::Clamp(NewArmor, 0.0f, SafeMax) : 0.0f;
    UE_MVVM_SET_PROPERTY_VALUE(MaxRegenerativeArmor, SafeMax);
    UE_MVVM_SET_PROPERTY_VALUE(RegenerativeArmor, SafeArmor);
    UE_MVVM_SET_PROPERTY_VALUE(RegenerativeArmorPercent, SafeMax > 0.0f ? SafeArmor / SafeMax : 0.0f);
}

void UTerPlayerHealthViewModel::BeginDestroy()
{
    StopListening();
    Super::BeginDestroy();
}
