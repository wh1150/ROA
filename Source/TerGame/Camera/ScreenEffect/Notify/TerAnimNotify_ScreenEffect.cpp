#include "Camera/ScreenEffect/Notify/TerAnimNotify_ScreenEffect.h"

#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "TerLogChannels.h"

#if WITH_EDITOR
void UTerAnimNotify_ScreenEffect::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	if (Target == ETerScreenEffectNotifyTarget::Radius && OuterRadius < InnerRadius)
	{
		OuterRadius = InnerRadius;
	}

	Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif

FString UTerAnimNotify_ScreenEffect::GetNotifyName_Implementation() const
{
	if (EntryTag.IsValid())
	{
		return FString::Printf(TEXT("Screen Effect: %s"), *EntryTag.ToString());
	}
	return TEXT("Screen Effect: Missing EntryTag");
}

void UTerAnimNotify_ScreenEffect::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	AActor* OwnerActor = MeshComp ? MeshComp->GetOwner() : nullptr;
	const UWorld* World = OwnerActor ? OwnerActor->GetWorld() : nullptr;
	if (!World || !World->IsGameWorld() || !EntryTag.IsValid())
	{
		return;
	}

	if (Target == ETerScreenEffectNotifyTarget::OwnerCamera)
	{
		FTerScreenEffectRequest Request;
		Request.EntryTag = EntryTag;
		Request.Instigator = OwnerActor;
		Request.Target = Cast<APawn>(OwnerActor);
		UTerScreenEffectFunctions::PlayScreenEffect(Request);
		return;
	}
	if (!SocketName.IsNone() && !MeshComp->DoesSocketExist(SocketName))
	{
		UE_LOG(LogTer, Warning, TEXT("Screen Effect Notify skipped: socket '%s' missing on %s (%s)."),
			*SocketName.ToString(), *GetNameSafe(MeshComp), *GetNameSafe(Animation));
		return;
	}

	FTransform Origin = MeshComp->GetComponentTransform();
	if (!SocketName.IsNone())
	{
		Origin = MeshComp->GetSocketTransform(SocketName, RTS_World);
	}
	const FVector Location = Origin.TransformPosition(LocationOffset);
#if ENABLE_DRAW_DEBUG
	if (bDrawDebugRadius && !Location.ContainsNaN()
		&& FMath::IsFinite(DebugDrawDuration) && DebugDrawDuration >= 0.0f
		&& UTerScreenEffectFunctions::CalculateRadiusAttenuation(0.0f, InnerRadius, OuterRadius) > 0.0f)
	{
		DrawDebugPoint(World, Location, 12.0f, FColor::Yellow, false, DebugDrawDuration);
		if (InnerRadius > 0.0f)
		{
			DrawDebugSphere(World, Location, InnerRadius, 32, FColor::Green, false, DebugDrawDuration, 0, 1.5f);
		}
		if (OuterRadius > 0.0f)
		{
			DrawDebugSphere(World, Location, OuterRadius, 32, FColor::Red, false, DebugDrawDuration, 0, 1.5f);
		}
	}
#endif
	UTerScreenEffectFunctions::PlayScreenEffectInRadius(MeshComp, EntryTag,
		Location, InnerRadius, OuterRadius, OwnerActor);
}
