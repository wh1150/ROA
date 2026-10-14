#include "Player/Animation/TerAnimNotify_CameraEffect.h"

#include "Camera/TerCameraMessages.h"
#include "Camera/TerCameraTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"

FString UTerAnimNotify_CameraEffect::GetNotifyName_Implementation() const
{
	return EffectTag.IsValid()
		? FString::Printf(TEXT("Camera Effect: %s"), *EffectTag.ToString())
		: TEXT("Camera Effect: Missing EffectTag");
}

void UTerAnimNotify_CameraEffect::Notify(
	USkeletalMeshComponent* MeshComp,
	UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	AActor* Instigator = MeshComp ? MeshComp->GetOwner() : nullptr;
	const UWorld* World = Instigator ? Instigator->GetWorld() : nullptr;
	if (!World || !World->IsGameWorld() || !EffectTag.IsValid()
		|| !UGameplayMessageSubsystem::HasInstance(Instigator))
	{
		return;
	}

	FTerCameraPlayEffectMessage Message;
	Message.Instigator = Instigator;
	Message.EffectTag = EffectTag;
	UGameplayMessageSubsystem::Get(Instigator).BroadcastMessage(TerCameraTags::Message_Effect_Play, Message);
}
