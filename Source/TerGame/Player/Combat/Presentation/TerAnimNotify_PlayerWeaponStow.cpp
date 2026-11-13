#include "Player/Combat/Presentation/TerAnimNotify_PlayerWeaponStow.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/TerPlayerAttackMessage.h"
#include "Player/TerPlayerTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerAnimNotify_PlayerWeaponStow)

void UTerAnimNotify_PlayerWeaponStow::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	// Editor previews have no message subsystem, so nothing is sent there.
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (Owner && UGameplayMessageSubsystem::HasInstance(Owner))
	{
		FTerPlayerWeaponStowMessage Message;
		Message.Character = Owner;
		UGameplayMessageSubsystem::Get(Owner).BroadcastMessage(TerPlayerTags::Message_Player_WeaponStow, Message);
	}
}

FString UTerAnimNotify_PlayerWeaponStow::GetNotifyName_Implementation() const
{
	return TEXT("Weapon Stow");
}
