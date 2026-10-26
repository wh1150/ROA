#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerFluidInteractionSubsystem.generated.h"

class UTerFluidInteractionReceiverComponent;
class UTerFluidInteractionProfile;
class UNiagaraDataChannelAsset;
class USkeletalMeshComponent;
class UTerFluidTrailPath;

/** Runtime receivers, scoped to one world. No manager actor or per-attack world scan. */
UCLASS()
class TERGAME_API UTerFluidInteractionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	void RegisterReceiver(UTerFluidInteractionReceiverComponent* Receiver);
	void UnregisterReceiver(UTerFluidInteractionReceiverComponent* Receiver);
	int32 TriggerInteraction(UTerFluidInteractionProfile* Profile, const FTransform& Transform);
	int32 AddTrailSegment(UTerFluidInteractionProfile* Profile, FVector Start, FVector End, float Scale, float DeltaTime, const FGuid& InteractionId, USkeletalMeshComponent* Mesh, FName SocketName);
	bool ClaimVelocityWrite(const FGuid& InteractionId, UNiagaraDataChannelAsset* Channel);
	int32 GetReceiverCount() const;
	int32 UpdateAuthoredTrail(UTerFluidTrailPath* Path, const FTransform& Anchor, float PreviousTime, float Time, float DeltaTime, const TArray<FGuid>& SegmentIds);
private:
	TArray<TWeakObjectPtr<UTerFluidInteractionReceiverComponent>> Receivers;
	TMap<FGuid, TSet<TWeakObjectPtr<UNiagaraDataChannelAsset>>> VelocityWrites;
	uint64 VelocityFrame = MAX_uint64;
};
