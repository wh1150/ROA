#include "TerAIHurtboxComponent.h"

#include "Physics/TerPhysics.h"

UAIHurtboxComponent::UAIHurtboxComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	SetSimulatePhysics(false);
	SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetCollisionObjectType(TerObjectType::Enemy);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(TerObjectType::Attack, ECR_Overlap);
}

EAIHitRegion UAIHurtboxComponent::GetHitRegion(const FHitResult& Hit)
{
	const UAIHurtboxComponent* Hurtbox = Cast<UAIHurtboxComponent>(Hit.GetComponent());
	return Hurtbox ? Hurtbox->Region : EAIHitRegion::Unknown;
}
