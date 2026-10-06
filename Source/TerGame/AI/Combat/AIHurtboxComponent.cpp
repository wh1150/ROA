#include "AIHurtboxComponent.h"

UAIHurtboxComponent::UAIHurtboxComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	SetSimulatePhysics(false);
	SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(ECC_GameTraceChannel4, ECR_Overlap);
	SetCollisionResponseToChannel(ECC_Visibility, ECR_Overlap);
}

EAIHitRegion UAIHurtboxComponent::GetHitRegion(const FHitResult& Hit)
{
	const UAIHurtboxComponent* Hurtbox = Cast<UAIHurtboxComponent>(Hit.GetComponent());
	return Hurtbox ? Hurtbox->Region : EAIHitRegion::Unknown;
}
