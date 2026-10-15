#include "Player/Animation/TerAnimNotify_CameraEffect.h"

#include "Camera/TerCameraMessages.h"
#include "Camera/TerCameraTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "TerLogChannels.h"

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
	UE_LOG(LogTer, Log, TEXT("CameraEffect Notify called: Animation=%s Owner=%s Mesh=%s EffectTag=%s"),
		*GetNameSafe(Animation), *GetNameSafe(Instigator), *GetNameSafe(MeshComp), *EffectTag.ToString());
	const bool bGameWorld = World && World->IsGameWorld();
	const bool bMessageSubsystemAvailable = bGameWorld && UGameplayMessageSubsystem::HasInstance(Instigator);
	if (!bGameWorld || !EffectTag.IsValid() || !bMessageSubsystemAvailable)
	{
		UE_LOG(LogTer, Warning, TEXT("CameraEffect Notify skipped: GameWorld=%d ValidTag=%d MessageSubsystem=%d"),
			bGameWorld, EffectTag.IsValid(), bMessageSubsystemAvailable);
		return;
	}

	FTerCameraPlayEffectMessage Message;
	Message.Instigator = Instigator;
	Message.EffectTag = EffectTag;
	UGameplayMessageSubsystem::Get(Instigator).BroadcastMessage(TerCameraTags::Message_Effect_Play, Message);
	UE_LOG(LogTer, Log, TEXT("CameraEffect Notify message broadcast: EffectTag=%s Owner=%s"),
		*EffectTag.ToString(), *GetNameSafe(Instigator));
}
