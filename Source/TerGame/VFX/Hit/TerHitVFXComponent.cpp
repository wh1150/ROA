#include "VFX/Hit/TerHitVFXComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/HitResult.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraMeshRendererProperties.h"
#include "VFX/BulletTime/TerBulletTimeNiagaraComponent.h"
#include "VFX/Hit/TerHitColorActor.h"
#include "VFX/Hit/TerHitColorProfile.h"

UTerHitVFXComponent::UTerHitVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FTerHitVFXSettings UTerHitVFXComponent::ResolveEffect(const FTerHitVFXRequest& Request) const
{
	const FTerHitVFXEntry* Effect = Request.ResolveEffect(Profile.Get());
	if (Effect)
	{
		return Effect->AttackEffect;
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
	FTerHitVFXSettings Effect = ResolveEffect(Request);
	FVector SlashDirection = FVector::ZeroVector;
	if (Request.bAlignAttackEffectToWeaponTrace)
	{
		// The hit retains the sweep of the blade sample that made contact.
		// Keep receiver sparks on their existing direction; only the weapon slash uses this tangent.
		SlashDirection = Hit.TraceEnd - Hit.TraceStart;
		if (SlashDirection.ContainsNaN() || SlashDirection.IsNearlyZero())
		{
			SlashDirection = Request.WeaponTraceDirection;
		}
	}
	if (Effect.System && !SlashDirection.ContainsNaN() && !SlashDirection.IsNearlyZero())
	{
		const FQuat AuthoredRotation = Effect.Offset.GetRotation();
		bool bHasMesh = false;
		bool bHasArc = false;
		for (const FNiagaraEmitterHandle& Handle : Effect.System->GetEmitterHandles())
		{
			const FVersionedNiagaraEmitterData* Data = Handle.GetInstance().GetEmitterData();
			if (!Handle.GetIsEnabled() || !Data) continue;
			for (const UNiagaraRendererProperties* Renderer : Data->GetRenderers())
			{
				bHasMesh |= Renderer && Renderer->GetIsEnabled() && Renderer->IsA<UNiagaraMeshRendererProperties>();
				bHasArc |= Handle.GetName() == TEXT("Arc") && Renderer && Renderer->GetIsEnabled()
					&& Renderer->IsA<UNiagaraMeshRendererProperties>();
			}
		}
		if (bHasMesh)
		{
			// X follows the contacted blade sample; Y points back toward the weapon pivot.
			// This fixes the arc's roll as well as its tangent, including reverse slashes.
			const FVector Inward = GetOwner()->GetActorLocation() - Hit.ImpactPoint;
			if (!FVector::VectorPlaneProject(Inward, SlashDirection.GetSafeNormal()).IsNearlyZero())
			{
				const FQuat SwingFrame = FRotationMatrix::MakeFromXY(SlashDirection, Inward).ToQuat();
				Effect.Offset.SetRotation(SlashDirection.ToOrientationQuat().Inverse() * SwingFrame * Effect.Offset.GetRotation());
			}
		}
		if (bHasArc)
		{
			if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(SourceActor, 0))
			{
				// The authored arc lies in XY. Keep its travel axis in the view plane
				// and its normal toward the camera, frozen at impact rather than ticking.
				const FVector ViewNormal = -Camera->GetCameraRotation().Vector();
				FVector ScreenDirection = FVector::VectorPlaneProject(SlashDirection.GetSafeNormal(), ViewNormal);
				if (ScreenDirection.SizeSquared() < 0.0025f)
				{
					ScreenDirection = FVector::VectorPlaneProject(Request.WeaponTraceDirection.GetSafeNormal(), ViewNormal);
				}
				if (ScreenDirection.SizeSquared() >= 0.0025f)
				{
					const FQuat ScreenFrame = FRotationMatrix::MakeFromXZ(ScreenDirection, ViewNormal).ToQuat();
					// Replace the swing frame while retaining the authored correction.
					Effect.Offset.SetRotation(SlashDirection.ToOrientationQuat().Inverse()
						* ScreenFrame * AuthoredRotation);
				}
			}
		}
	}
	PlayEffect(Effect, SourceActor, Hit, ImpactTransform, SlashDirection);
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
	const FTerHitColorLayers* Layers = Effect.ColorPreservation
		? Effect.ColorPreservation->Systems.Find(Effect.System) : nullptr;
	ATerHitColorActor* ColorCapture = Layers && Layers->ColorSystem
		? ATerHitColorActor::GetOrCreate(IsValid(SourceActor) ? SourceActor->GetWorld() : nullptr, Effect.ColorPreservation)
		: nullptr;
	UPrimitiveComponent* HitComponent = Hit.GetComponent();
	const bool bAttach = Effect.bAttachToHitComponent && HitComponent;
	FTransform SpawnTransform = bAttach
		? Transform.GetRelativeTransform(HitComponent->GetSocketTransform(Hit.BoneName)) : Transform;
	SpawnTransform.SetScale3D(Transform.GetScale3D());
	auto SpawnLayer = [&](UNiagaraSystem* System, bool bColorLayer)
	{
		if (!System) return;
		UTerBulletTimeNiagaraComponent* Component = UTerBulletTimeNiagaraComponent::Spawn(System, SourceActor,
			SpawnTransform, bAttach ? HitComponent : nullptr, bAttach ? Hit.BoneName : NAME_None, true, false);
		if (!Component) return;
		if (bScreenSpaceRotation) Component->SetVariableFloat(SlashRotationParameter, SlashRotationDegrees);
		if (bColorLayer) ColorCapture->RegisterEffect(Component);
		Component->Activate(true);
	};
	if (ColorCapture)
	{
		SpawnLayer(Layers->SceneSystem, false);
		SpawnLayer(Layers->ColorSystem, true);
	}
	else
	{
		SpawnLayer(Effect.System, false);
	}

}

UTerHitVFXComponent* UTerHitVFXComponent::Find(AActor* Actor)
{
	return IsValid(Actor) ? Actor->FindComponentByClass<UTerHitVFXComponent>() : nullptr;
}
