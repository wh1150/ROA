#include "VFX/TerFluidInteractionSubsystem.h"
#include "VFX/TerFluidInteractionReceiverComponent.h"
#include "VFX/TerFluidInteractionProfile.h"
#include "NiagaraDataChannelAsset.h"
#include "EngineGlobals.h"

void UTerFluidInteractionSubsystem::RegisterReceiver(UTerFluidInteractionReceiverComponent* Receiver)
{
	if (IsValid(Receiver) && Receiver->GetWorld() == GetWorld()) { Receivers.AddUnique(Receiver); }
}

void UTerFluidInteractionSubsystem::UnregisterReceiver(UTerFluidInteractionReceiverComponent* Receiver)
{
	Receivers.RemoveAll([Receiver](const auto& Entry) { return !Entry.IsValid() || Entry.Get() == Receiver; });
}

int32 UTerFluidInteractionSubsystem::GetReceiverCount() const
{
	int32 Count = 0;
	for (const auto& Entry : Receivers) { Count += Entry.IsValid() ? 1 : 0; }
	return Count;
}

int32 UTerFluidInteractionSubsystem::TriggerInteraction(UTerFluidInteractionProfile* Profile, const FTransform& Transform)
{
	if (!IsValid(Profile)) { return 0; }
	Receivers.RemoveAll([](const auto& Entry) { return !Entry.IsValid(); });
	const FGuid InteractionId = FGuid::NewGuid();
	int32 Count = 0;
	for (const auto& Entry : Receivers)
	{
		if (auto* Receiver = Entry.Get(); Receiver && Receiver->CanAffect(Profile, Transform))
		{
			Count += Receiver->TriggerRegisteredInteraction(Profile, Transform, InteractionId) ? 1 : 0;
		}
	}
	return Count;
}

bool UTerFluidInteractionSubsystem::ClaimVelocityWrite(const FGuid& InteractionId, UNiagaraDataChannelAsset* Channel)
{
	// All overlapping containers may read the same global channel. Write one impulse,
	// while each receiver independently masks its own source texture.
	if (VelocityFrame != GFrameCounter) { VelocityWrites.Reset(); VelocityFrame = GFrameCounter; }
	auto& Channels = VelocityWrites.FindOrAdd(InteractionId);
	if (Channels.Contains(Channel)) { return false; }
	Channels.Add(Channel);
	return true;
}

int32 UTerFluidInteractionSubsystem::AddTrailSegment(UTerFluidInteractionProfile* Profile, FVector Start, FVector End, float Scale, float DeltaTime, const FGuid& InteractionId, USkeletalMeshComponent* Mesh, FName SocketName)
{
	Receivers.RemoveAll([](const auto& Entry) { return !Entry.IsValid(); });
	int32 Count = 0;
	for (const auto& Entry : Receivers)
	{
		if (auto* Receiver = Entry.Get()) { Count += Receiver->AddTrailSegment(Profile, Start, End, Scale, DeltaTime, InteractionId, Mesh, SocketName) ? 1 : 0; }
	}
	return Count;
}

int32 UTerFluidInteractionSubsystem::UpdateAuthoredTrail(UTerFluidTrailPath* Path, const FTransform& Anchor, float PreviousTime, float Time, float DeltaTime, const TArray<FGuid>& SegmentIds)
{
	Receivers.RemoveAll([](const auto& Entry) { return !Entry.IsValid(); });
	int32 Count = 0;
	for (const auto& Entry : Receivers)
	{
		if (auto* Receiver = Entry.Get()) { Count += Receiver->UpdateAuthoredTrail(Path, Anchor, PreviousTime, Time, DeltaTime, SegmentIds) ? 1 : 0; }
	}
	return Count;
}
