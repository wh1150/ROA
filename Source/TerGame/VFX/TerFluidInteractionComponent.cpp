#include "VFX/TerFluidInteractionComponent.h"
#include "VFX/TerFluidInteractionProfile.h"
#include "VFX/TerFluidInteractionReceiverComponent.h"
#include "VFX/TerFluidInteractionSubsystem.h"
#include "Engine/World.h"
#include "Components/SkeletalMeshComponent.h"
#include "VFX/TerFluidTrailPath.h"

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

void UTerFluidInteractionComponent::BeginTrail(const UObject* Source, USkeletalMeshComponent* Mesh, FName SocketName)
{
	if (Source && Mesh && !SocketName.IsNone() && Mesh->DoesSocketExist(SocketName)) { TrailSamples.Add(Source, FTrailSource()); }
}

void UTerFluidInteractionComponent::UpdateTrail(const UObject* Source, USkeletalMeshComponent* Mesh, FName SocketName, UTerFluidInteractionProfile* Profile, float DeltaTime)
{
	FTrailSource* Sample = TrailSamples.Find(Source);
	UTerFluidInteractionProfile* Selected = Profile ? Profile : DefaultProfile.Get();
	if (!Sample || !IsValid(Selected) || !Mesh || !Mesh->DoesSocketExist(SocketName) || DeltaTime <= 0 || !GetWorld()) { return; }
	const FVector Current = Mesh->GetSocketLocation(SocketName);
	// NotifyBegin can run before the new pose has finalized; sample the hit on the first tick.
	if (!Sample->bHasImpactPoint) { Sample->ImpactPoint = Current; Sample->bHasImpactPoint = true; return; }
	const float Scale = Mesh->GetComponentScale().GetAbsMax();
	if (FVector::DistSquared(Sample->ImpactPoint, Current) < FMath::Square(FMath::Max(Selected->Radius * Scale * .1f, 1.f))) { return; }
	if (ReceiverActor)
	{
		if (auto* Receiver = IsValid(ReceiverActor) ? ReceiverActor->FindComponentByClass<UTerFluidInteractionReceiverComponent>() : nullptr)
		{
			Receiver->AddTrailSegment(Selected, Sample->ImpactPoint, Current, Scale, DeltaTime, Sample->InteractionId, Mesh, SocketName);
		}
	}
	else { GetWorld()->GetSubsystem<UTerFluidInteractionSubsystem>()->AddTrailSegment(Selected, Sample->ImpactPoint, Current, Scale, DeltaTime, Sample->InteractionId, Mesh, SocketName); }
}

void UTerFluidInteractionComponent::EndTrail(const UObject* Source) { TrailSamples.Remove(Source); }

void UTerFluidInteractionComponent::BeginAuthoredTrail(const UObject* Source, USkeletalMeshComponent* Mesh, UTerFluidTrailPath* Path)
{
	if (!Source || !Mesh || !Path || !Path->IsValidPath()) { return; }
	FTrailSource Sample;
	Sample.Anchor = Mesh->GetComponentTransform();
	for (int32 I = 1; I < Path->Points.Num(); ++I) { Sample.SegmentIds.Add(FGuid::NewGuid()); }
	TrailSamples.Add(Source, MoveTemp(Sample));
}

void UTerFluidInteractionComponent::UpdateAuthoredTrail(const UObject* Source, UTerFluidTrailPath* Path, float Time, float DeltaTime)
{
	auto* Sample = TrailSamples.Find(Source);
	if (!Sample || !Path || !Path->IsValidPath() || !GetWorld() || Time < Sample->PreviousTime || DeltaTime <= 0) { return; }
	Time = FMath::Clamp(Time, 0.f, Path->EndTime - Path->StartTime);
	if (ReceiverActor)
	{
		if (auto* Receiver = IsValid(ReceiverActor) ? ReceiverActor->FindComponentByClass<UTerFluidInteractionReceiverComponent>() : nullptr)
		{
			Receiver->UpdateAuthoredTrail(Path, Sample->Anchor, Sample->PreviousTime, Time, DeltaTime, Sample->SegmentIds);
		}
	}
	else { GetWorld()->GetSubsystem<UTerFluidInteractionSubsystem>()->UpdateAuthoredTrail(Path, Sample->Anchor, Sample->PreviousTime, Time, DeltaTime, Sample->SegmentIds); }
	Sample->PreviousTime = Time;
}
