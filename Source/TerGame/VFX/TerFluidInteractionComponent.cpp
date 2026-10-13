#include "VFX/TerFluidInteractionComponent.h"
#include "VFX/TerFluidInteractionProfile.h"
#include "VFX/TerFluidInteractionReceiverComponent.h"

bool UTerFluidInteractionComponent::TriggerInteraction(FTransform WorldTransform, UTerFluidInteractionProfile* Profile)
{
	if (!ReceiverActor) { return false; }
	if (!Receiver || Receiver->GetOwner() != ReceiverActor) { Receiver = ReceiverActor->FindComponentByClass<UTerFluidInteractionReceiverComponent>(); }
	return Receiver && Receiver->TriggerInteraction(Profile ? Profile : DefaultProfile.Get(), WorldTransform);
}
