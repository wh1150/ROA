#include "VFX/Hit/TerHitVFXComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/HitResult.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraSystem.h"
#include "VFX/BulletTime/TerBulletTimeNiagaraComponent.h"

UTerHitVFXComponent::UTerHitVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FTerHitVFXSettings UTerHitVFXComponent::ResolveEffect(const FTerHitVFXRequest& Request) const
{
	const FTerHitVFXEntry* Effect = Request.ResolveEffect(Profile.Get());
	if (Effect && Role == ETerHitVFXRole::Attack)
	{
		return Effect->AttackEffect;
	}
	return FTerHitVFXSettings();
}

bool UTerHitVFXComponent::IsConfigured(const FTerHitVFXRequest& Request) const
{
	return Role == ETerHitVFXRole::Attack && Request.ResolveEffect(Profile.Get()) != nullptr;
}

bool UTerHitVFXComponent::PlayHitVFX(const FTerHitVFXRequest& Request,
	AActor* SourceActor, const FHitResult& Hit, const FTransform& ImpactTransform)
{
	if (!IsConfigured(Request))
	{
		return false;
	}
	const FTerHitVFXSettings Effect = ResolveEffect(Request);
	PlayEffect(Effect, SourceActor, Hit, ImpactTransform,
		Role == ETerHitVFXRole::Attack && Request.bAlignAttackEffectToWeaponTrace
			? Request.WeaponTraceDirection : FVector::ZeroVector);
	return true;
}

void UTerHitVFXComponent::PlayEffect(const FTerHitVFXSettings& Effect,
	AActor* SourceActor, const FHitResult& Hit, const FTransform& ImpactTransform,
	const FVector& WeaponTraceDirection)
{
	if (!Effect.System)
	{
		return;
	}
	FTransform Transform = Effect.Offset * ImpactTransform;
	if (!WeaponTraceDirection.ContainsNaN() && !WeaponTraceDirection.IsNearlyZero())
	{
		// Keep the authored position offset in the original impact frame.
		Transform.SetRotation(WeaponTraceDirection.ToOrientationQuat() * Effect.Offset.GetRotation());
	}
	static const FName SlashRotationParameter(TEXT("User.SlashRotationDegrees"));
	const bool bScreenSpaceRotation = Effect.System->GetExposedParameters().IndexOf(
		FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), SlashRotationParameter)) != INDEX_NONE;
	float SlashRotationDegrees = 90.0f;
	if (bScreenSpaceRotation)
	{
		if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(SourceActor, 0))
		{
			const FVector ViewDirection = Camera->GetCameraRotation().UnrotateVector(Transform.GetRotation().GetAxisX());
			if (FMath::Square(ViewDirection.Y) + FMath::Square(ViewDirection.Z) > KINDA_SMALL_NUMBER)
			{
				// The slash texture's long axis is sprite V, so zero rotation is vertical.
				SlashRotationDegrees = FMath::RadiansToDegrees(FMath::Atan2(ViewDirection.Y, ViewDirection.Z));
			}
		}
	}
	UTerBulletTimeNiagaraComponent* Component;
	UPrimitiveComponent* HitComponent = Hit.GetComponent();
	if (Effect.bAttachToHitComponent && HitComponent)
	{
		FTransform RelativeTransform = Transform.GetRelativeTransform(HitComponent->GetSocketTransform(Hit.BoneName));
		RelativeTransform.SetScale3D(Transform.GetScale3D());
		Component = UTerBulletTimeNiagaraComponent::Spawn(Effect.System, SourceActor,
			RelativeTransform, HitComponent, Hit.BoneName, true, !bScreenSpaceRotation);
	}
	else
	{
		Component = UTerBulletTimeNiagaraComponent::Spawn(Effect.System, SourceActor,
			Transform, nullptr, NAME_None, true, !bScreenSpaceRotation);
	}
	if (Component && bScreenSpaceRotation)
	{
		Component->SetVariableFloat(SlashRotationParameter, SlashRotationDegrees);
		Component->Activate(true);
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
