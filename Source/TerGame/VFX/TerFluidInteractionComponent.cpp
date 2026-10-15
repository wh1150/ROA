#include "VFX/TerFluidInteractionComponent.h"
#include "VFX/TerFluidInteractionProfile.h"
#include "VFX/TerFluidInteractionReceiverComponent.h"
#include "VFX/TerFluidInteractionSubsystem.h"
#include "Engine/World.h"

bool UTerFluidInteractionComponent::TriggerInteraction(FTransform WorldTransform, UTerFluidInteractionProfile* Profile)
{
	UTerFluidInteractionProfile* SelectedProfile = Profile ? Profile : DefaultProfile.Get();
	if (!IsValid(SelectedProfile) || !GetWorld()) { return false; }
	if (ReceiverActor)
	{
		auto* Receiver = IsValid(ReceiverActor) ? ReceiverActor->FindComponentByClass<UTerFluidInteractionReceiverComponent>() : nullptr;
		return Receiver && Receiver->TriggerInteraction(SelectedProfile, WorldTransform);
	}
	return GetWorld()->GetSubsystem<UTerFluidInteractionSubsystem>()->TriggerInteraction(SelectedProfile, WorldTransform) > 0;
}
