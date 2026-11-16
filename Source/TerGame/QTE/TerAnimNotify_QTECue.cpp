#include "QTE/TerAnimNotify_QTECue.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "QTE/TerQTETags.h"
#include "QTE/TerQTETypes.h"

UTerAnimNotify_QTECue::UTerAnimNotify_QTECue()
{
	CueTag = TerQTETags::Cue_Training;
}

FString UTerAnimNotify_QTECue::GetNotifyName_Implementation() const
{
	return CueTag.IsValid()
		? FString::Printf(TEXT("QTE Cue (%s)"), *CueTag.GetTagName().ToString())
		: FString(TEXT("QTE Cue"));
}

void UTerAnimNotify_QTECue::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (!World || !World->IsGameWorld() || !Owner || !CueTag.IsValid()
		|| !UGameplayMessageSubsystem::HasInstance(World))
	{
		return;
	}
	FTerQTECueMessage Message;
	Message.Actor = Owner;
	Message.CueTag = CueTag;
	Message.Animation = Animation;
	UGameplayMessageSubsystem::Get(World).BroadcastMessage(TerQTETags::Message_Cue, Message);
}
