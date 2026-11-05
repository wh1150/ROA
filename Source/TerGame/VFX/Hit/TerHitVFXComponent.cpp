#include "VFX/Hit/TerHitVFXComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/HitResult.h"
#include "GameFramework/Actor.h"
#include "VFX/BulletTime/TerBulletTimeNiagaraComponent.h"

UTerHitVFXComponent::UTerHitVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FTerHitVFXSettings UTerHitVFXComponent::ResolveEffect(const FTerHitVFXRequest& Request) const
{
	const FTerHitVFXEntry* Effect = Request.ResolveEffect(Profile.Get());
	if (Effect)
	{
		return Role == ETerHitVFXRole::Attack ? Effect->AttackEffect : Effect->ReceiveEffect;
	}
	return FTerHitVFXSettings();
}

bool UTerHitVFXComponent::IsConfigured(const FTerHitVFXRequest& Request) const
{
	return Request.ResolveEffect(Profile.Get()) != nullptr;
}

bool UTerHitVFXComponent::PlayHitVFX(const FTerHitVFXRequest& Request,
	AActor* SourceActor, const FHitResult& Hit, const FTransform& ImpactTransform)
{
	if (!IsConfigured(Request))
	{
		return false;
	}
	const FTerHitVFXSettings Effect = ResolveEffect(Request);
	PlayEffect(Effect, SourceActor, Hit, ImpactTransform);
	return true;
}

void UTerHitVFXComponent::PlayEffect(const FTerHitVFXSettings& Effect,
	AActor* SourceActor, const FHitResult& Hit, const FTransform& ImpactTransform)
{
	if (!Effect.System)
	{
		return;
	}
	const FTransform Transform = Effect.Offset * ImpactTransform;
	UPrimitiveComponent* HitComponent = Hit.GetComponent();
	if (Effect.bAttachToHitComponent && HitComponent)
	{
		FTransform RelativeTransform = Transform.GetRelativeTransform(HitComponent->GetSocketTransform(Hit.BoneName));
		RelativeTransform.SetScale3D(Transform.GetScale3D());
		UTerBulletTimeNiagaraComponent::Spawn(Effect.System, SourceActor, RelativeTransform, HitComponent, Hit.BoneName);
	}
	else
	{
		UTerBulletTimeNiagaraComponent::Spawn(Effect.System, SourceActor, Transform);
	}
}

UTerHitVFXComponent* UTerHitVFXComponent::Find(AActor* Actor, ETerHitVFXRole InRole)
{
	if (IsValid(Actor))
	{
		const TInlineComponentArray<UTerHitVFXComponent*> Components(Actor);
		for (UTerHitVFXComponent* Component : Components)
		{
			if (Component->Role == InRole)
			{
				return Component;
			}
		}
	}
	return nullptr;
}
