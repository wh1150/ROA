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
	SetCollisionObjectType(ECC_GameTraceChannel6);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(ECC_GameTraceChannel7, ECR_Overlap);
}

EAIHitRegion UAIHurtboxComponent::GetHitRegion(const FHitResult& Hit)
{
	const UAIHurtboxComponent* Hurtbox = Cast<UAIHurtboxComponent>(Hit.GetComponent());
	return Hurtbox ? Hurtbox->Region : EAIHitRegion::Unknown;
}
