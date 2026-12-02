#include "Character/BodyPart/TerWingVfxNotify.h"

#include "Animation/AnimMontage.h"
#include "Character/BodyPart/TerWingActor.h"
#include "Components/SkeletalMeshComponent.h"

FString UTerWingVfxNotify::GetNotifyName_Implementation() const
{
	// the editor track shows the VFX name: "Wing VFX: Fire"
	const FString Name = VfxTag.GetTagName().ToString();
	const FString Prefix = TEXT("Ter.BodyParts.Wing.VFX.");
	return FString::Printf(TEXT("Wing VFX: %s"), VfxTag.IsValid() ? *(Name.StartsWith(Prefix) ? Name.RightChop(Prefix.Len()) : Name) : TEXT("(none)"));
}

void UTerWingVfxNotify::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);
	if (ATerWingActor* Wing = Cast<ATerWingActor>(MeshComp ? MeshComp->GetOwner() : nullptr))
	{
		Wing->PlayVfx(VfxTag, Cast<UAnimMontage>(Animation));
	}
}
