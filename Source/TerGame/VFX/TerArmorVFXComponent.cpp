#include "VFX/TerArmorVFXComponent.h"

#include "Boss/TerBossArmorComponent.h"
#include "Components/ArrowComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Materials/MaterialInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Physics/TerPhysics.h"
#include "TimerManager.h"
#include "VFX/TerArmorPresentationSubsystem.h"
#include "VFX/TerArmorVFXProfile.h"

namespace
{
void ApplyParameters(UNiagaraComponent* Component, const FTerArmorVFXEffect& Effect)
{
	for (const auto& Parameter : Effect.FloatParameters) Component->SetVariableFloat(Parameter.Key, Parameter.Value);
	for (const auto& Parameter : Effect.ColorParameters) Component->SetVariableLinearColor(Parameter.Key, Parameter.Value);
}
}

UTerArmorVFXComponent::UTerArmorVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

USkeletalMeshComponent* UTerArmorVFXComponent::ResolveMesh() const
{
	const AActor* Owner = GetOwner();
	if (const ACharacter* Character = Cast<ACharacter>(Owner)) return Character->GetMesh();
	return Owner ? Owner->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
}

void UTerArmorVFXComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!Profile || !GetOwner()) return;
	Mesh = ResolveMesh();
	Armor = GetOwner()->FindComponentByClass<UBossArmorComponent>();
	if (!Mesh || !Armor) return;
	CachePresentationMeshes();
	Combat = GetOwner()->FindComponentByClass<UTerCombatComponent>();
	if (Combat && Profile->PresentationVersion == TerArmorPresentation::DataVersion)
	{
		Combat->SetReactionMontageOverride(ETerCombatReaction::Death, Profile->Death.Montage);
		Combat->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleCombatReaction);
	}
	RuntimeParts.SetNum(Profile->Parts.Num());
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(GetOwner());
	static const FName VisualTag(TEXT("ArmorVisual"));
	for (int32 Index = 0; Index < Profile->Parts.Num(); ++Index)
		for (USkeletalMeshComponent* Visual : Meshes)
			if (Visual->ComponentHasTag(VisualTag) && Visual->ComponentHasTag(Profile->Parts[Index].EntryId))
				RuntimeParts[Index].Visuals.Add(Visual);
	Armor->OnArmorEntryChanged.AddUniqueDynamic(this, &ThisClass::HandleArmorChanged);
	// Armor may have initialized before this component's BeginPlay. Do not replay old explosions.
	for (int32 Index = 0; Index < Profile->Parts.Num(); ++Index)
	{
		FBossArmorEntryState State;
		if (Armor->GetArmorEntryState(Profile->Parts[Index].EntryId, State) && State.bValid)
		{
			UpdatePart(Index, State.MaxArmor > 0.0f && State.CurrentArmor <= 0.0f, false);
		}
	}
}

void UTerArmorVFXComponent::HandleArmorChanged(FName EntryId, float CurrentArmor, float MaxArmor)
{
	if (!Profile) return;
	for (int32 Index = 0; Index < Profile->Parts.Num(); ++Index)
	{
		if (Profile->Parts[Index].EntryId != EntryId) continue;
		UpdatePart(Index, MaxArmor > 0.0f && CurrentArmor <= 0.0f, true);
		break;
	}
}

void UTerArmorVFXComponent::UpdatePart(int32 Index, bool bBroken, bool bAllowBreakBurst)
{
	if (!RuntimeParts.IsValidIndex(Index)) return;
	FTerArmorVFXRuntimePart& Runtime = RuntimeParts[Index];
	const bool bNewBreak = bAllowBreakBurst && Runtime.bHasArmorState && !Runtime.bBroken && bBroken;
	UpdateVisuals(Index, bBroken, bNewBreak);
	if (bNewBreak)
	{
		SpawnBreak(Profile->Parts[Index]);
	}
	Runtime.bHasArmorState = true;
	Runtime.bBroken = bBroken;
	RefreshDamageRegistration();
}

UTerArmorPresentationSubsystem* UTerArmorVFXComponent::Budget() const
{
	return GetWorld() ? GetWorld()->GetSubsystem<UTerArmorPresentationSubsystem>() : nullptr;
}

void UTerArmorVFXComponent::UpdateVisuals(int32 Index, bool bBroken, bool bSpawnPieces)
{
	if (bSpawnPieces && Mesh && Budget() && GetOwner())
	{
		FBox Bounds(ForceInit);
		for (const auto& Weak : RuntimeParts[Index].Visuals) if (Weak.IsValid()) Bounds += Weak->Bounds.GetBox();
		Budget()->SpawnDebris(Profile->Parts[Index].Debris, Mesh,
			Bounds.IsValid ? Bounds.GetCenter() : GetOwner()->GetActorLocation(), GetOwner()->GetVelocity());
	}
	for (const auto& Weak : RuntimeParts[Index].Visuals)
		if (USkeletalMeshComponent* Visual = Weak.Get()) Visual->SetVisibility(!bBroken);
}

void UTerArmorVFXComponent::RefreshDamageRegistration()
{
	if (!Budget() || GetNetMode() == NM_DedicatedServer) return;
	const bool bWanted = bDeathDamage || bShowDamageWhileIntact
		|| RuntimeParts.ContainsByPredicate([](const auto& Part) { return Part.bBroken; });
	Budget()->UpdateDamageSource(this, bWanted);
}

void UTerArmorVFXComponent::SetDamageBudgetGranted(bool bGranted)
{
	bDamageBudgetGranted = bGranted;
	for (int32 Index = 0; Index < RuntimeParts.Num(); ++Index)
		SetDamageShown(Index, bGranted && (RuntimeParts[Index].bBroken || bShowDamageWhileIntact || bDeathDamage));
}

UNiagaraComponent* UTerArmorVFXComponent::SpawnAttached(
	const FTerArmorVFXEffect& Effect, const FTerArmorVFXAttachment& Attachment)
{
	if (!Effect.System || !Mesh || !Mesh->DoesSocketExist(Attachment.SocketName)) return nullptr;
	UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAttached(Effect.System, Mesh,
		Attachment.SocketName, Attachment.Offset.GetLocation(), Attachment.Offset.Rotator(),
		EAttachLocation::KeepRelativeOffset, false, false, ENCPoolMethod::ManualRelease, true);
	if (!Component) return nullptr;
	Component->SetRelativeScale3D(Attachment.Offset.GetScale3D());
	ApplyParameters(Component, Effect);
	Component->Activate(true);
	return Component;
}

void UTerArmorVFXComponent::SetDamageShown(int32 Index, bool bShow)
{
	if (!Profile || !Profile->Effects || !RuntimeParts.IsValidIndex(Index)) return;
	FTerArmorVFXRuntimePart& Runtime = RuntimeParts[Index];
	if (Runtime.bDamageShown == bShow && (!bShow || (IsValid(Runtime.Smoke) && IsValid(Runtime.Sparks)))) return;
	Runtime.bDamageShown = bShow;
	if (!bShow)
	{
		ReleaseDamageComponent(Runtime.Smoke, !bDamageBudgetGranted);
		ReleaseDamageComponent(Runtime.Sparks, !bDamageBudgetGranted);
		return;
	}
	const FTerArmorVFXPart& Part = Profile->Parts[Index];
	if (IsValid(Runtime.Smoke)) Runtime.Smoke->Activate(true);
	else Runtime.Smoke = SpawnAttached(Profile->Effects->SmokeEffect, Part.Smoke);
	if (IsValid(Runtime.Sparks)) Runtime.Sparks->Activate(true);
	else Runtime.Sparks = SpawnAttached(Profile->Effects->SparksEffect, Part.Sparks);
}

void UTerArmorVFXComponent::SpawnBreak(const FTerArmorVFXPart& Part)
{
	if (!Profile || !Profile->Effects || !Mesh || !Mesh->DoesSocketExist(Part.Break.SocketName)) return;
	const FTerArmorVFXEffect& Effect = Profile->Effects->BreakEffect;
	if (!Effect.System) return;
	const FTransform Transform = Part.Break.Offset * Mesh->GetSocketTransform(Part.Break.SocketName);
	UNiagaraComponent* Component = Budget() ? Budget()->SpawnBurst(Effect.System, Transform) : nullptr;
	if (Component)
	{
		ApplyParameters(Component, Effect);
		Component->Activate(true);
	}
}

void UTerArmorVFXComponent::SetShowDamageWhileIntact(bool bShow)
{
	bShowDamageWhileIntact = bShow;
	RefreshDamageRegistration();
}

void UTerArmorVFXComponent::ReleaseDamageComponent(TObjectPtr<UNiagaraComponent>& Component, bool bImmediate)
{
	if (IsValid(Component))
	{
		if (bImmediate) Component->DeactivateImmediate();
		// ManualRelease itself deactivates and waits for living particles to complete.
		Component->ReleaseToPool();
	}
	Component = nullptr;
}

void UTerArmorVFXComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Armor) Armor->OnArmorEntryChanged.RemoveDynamic(this, &ThisClass::HandleArmorChanged);
	if (Combat) Combat->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleCombatReaction);
	GetWorld()->GetTimerManager().ClearTimer(DeathWatchdog);
	GetWorld()->GetTimerManager().ClearTimer(DissolveTimer);
	GetWorld()->GetTimerManager().ClearTimer(CleanupTimer);
	if (Budget()) Budget()->Unregister(this);
	for (auto& Part : RuntimeParts)
	{
		ReleaseDamageComponent(Part.Smoke, true);
		ReleaseDamageComponent(Part.Sparks, true);
	}
	RuntimeParts.Reset();
	Super::EndPlay(EndPlayReason);
}

void UTerArmorVFXComponent::CachePresentationMeshes()
{
	bInitialActorCollision=GetOwner()->GetActorEnableCollision();
	bInitialBlendPhysics=Mesh->bBlendPhysics;
	TInlineComponentArray<UPrimitiveComponent*> Primitives(GetOwner());
	static const FName DissolveTag(TEXT("CorpseDissolve"));
	static const FName WeaponTag(TEXT("ArmorDeathWeapon"));
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		if (!Primitive->ComponentHasTag(DissolveTag) && !Primitive->ComponentHasTag(WeaponTag)
			&& !Primitive->IsA<UCapsuleComponent>() && !Primitive->IsA<UAIHurtboxComponent>()) continue;
		FInitialPrimitiveState& State = InitialPrimitives.AddDefaulted_GetRef();
		State.Component = Primitive; State.Parent = Primitive->GetAttachParent();
		State.Socket = Primitive->GetAttachSocketName(); State.RelativeTransform = Primitive->GetRelativeTransform();
		State.CollisionProfile = Primitive->GetCollisionProfileName();
		State.Responses = Primitive->GetCollisionResponseToChannels(); State.Collision = Primitive->GetCollisionEnabled();
		if (USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(Primitive))
		{
			if (Skeletal->GetFName()==TEXT("ArmorRemnant_Body") && Profile->RetainedMesh)
				Skeletal->SetSkeletalMeshAsset(Profile->RetainedMesh);
			if (Primitive->ComponentHasTag(DissolveTag))
			{
				// Normalizes old placed-instance overrides without changing unrelated weapon materials.
				for (int32 Slot=0; Slot<Skeletal->GetNumMaterials(); ++Slot)
					for (const auto& Pair : Profile->Death.Materials)
						if (Skeletal->GetMaterial(Slot)==Pair.Dissolving) Skeletal->SetMaterial(Slot,Pair.Intact);
				DissolveMeshes.Add(Skeletal);
				Skeletal->SetCustomPrimitiveDataFloat(TerArmorPresentation::DissolveStartIndex, 0);
				Skeletal->SetCustomPrimitiveDataFloat(TerArmorPresentation::DissolveDurationIndex, 1);
			}
			if (Skeletal != Mesh && Skeletal->LeaderPoseComponent.IsValid())
			{
				Skeletal->SetLeaderPoseComponent(Skeletal->LeaderPoseComponent.Get(), true, false);
				Skeletal->SetComponentTickEnabled(false);
			}
		}
	}
}

void UTerArmorVFXComponent::HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection)
{
	if (Result.Reaction != ETerCombatReaction::Death || DeathPhase != EDeathPhase::Alive) return;
	DeathPhase = EDeathPhase::Malfunction;
	bDeathDamage = true;
	RefreshDamageRegistration();
	GetWorld()->GetTimerManager().SetTimer(DeathWatchdog, this, &ThisClass::TriggerDeathExplosion,
		FMath::Max(0.1f, Profile->Death.MaxMalfunctionDuration), false);
}

void UTerArmorVFXComponent::TriggerDeathExplosion()
{
	if (DeathPhase != EDeathPhase::Malfunction || !Mesh || !GetOwner()) return;
	DeathPhase = EDeathPhase::Exploded;
	GetWorld()->GetTimerManager().ClearTimer(DeathWatchdog);
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (Budget() && !Budget()->RegisterCorpse(this)) { GetOwner()->Destroy(); return; }
		GetOwner()->SetActorEnableCollision(true);
		for (const FInitialPrimitiveState& State : InitialPrimitives)
		{
			UPrimitiveComponent* Primitive = State.Component.Get();
			if (!Primitive) continue;
			if (Primitive->IsA<UCapsuleComponent>() || Primitive->IsA<UAIHurtboxComponent>())
				Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			if (Primitive->ComponentHasTag(TEXT("ArmorDeathWeapon")))
			{
				Primitive->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
				Primitive->SetCollisionObjectType(ECC_PhysicsBody);
				Primitive->SetCollisionResponseToAllChannels(ECR_Ignore);
				Primitive->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
				Primitive->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
				Primitive->SetCollisionResponseToChannel(TerObjectType::Obstacle, ECR_Block);
				Primitive->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
				Primitive->SetSimulatePhysics(true);
			}
		}
		Mesh->SetCollisionProfileName(TEXT("Ragdoll"));
		Mesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Mesh->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(TerObjectType::Enemy, ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		Mesh->SetSimulatePhysics(true);
		Mesh->WakeAllRigidBodies();
		for (const auto& Impulse : Profile->Death.Impulses)
		{
			Mesh->BreakConstraint(FVector::ZeroVector, Mesh->GetSocketLocation(Impulse.Bone), Impulse.Bone);
			Mesh->AddImpulse(GetOwner()->GetActorTransform().TransformVectorNoScale(Impulse.Velocity), Impulse.Bone, true);
			Mesh->AddAngularImpulseInDegrees(Impulse.AngularVelocity, Impulse.Bone, true);
		}
		Mesh->AddImpulse(FMath::VRandCone(FVector::UpVector, FMath::DegreesToRadians(Profile->Death.TorsoConeDegrees))*Profile->Death.TorsoSpeed,Profile->Death.TorsoBone,true);
		Mesh->AddAngularImpulseInDegrees(FMath::VRand()*Profile->Death.TorsoSpin,Profile->Death.TorsoBone,true);
		if (Budget())
		{
			if (Profile->Death.ExplosionSound && Budget()->IsInDetailRange(Mesh->GetSocketLocation(Profile->Death.ExplosionSocket)))
				UGameplayStatics::PlaySoundAtLocation(this,Profile->Death.ExplosionSound,
					Mesh->GetSocketLocation(Profile->Death.ExplosionSocket),Profile->Death.ExplosionVolume);
			if (UNiagaraComponent* Explosion = Budget()->SpawnBurst(Profile->Death.Explosion,
				Profile->Death.ExplosionOffset * Mesh->GetSocketTransform(Profile->Death.ExplosionSocket)))
				Explosion->Activate(true);
		}
	}
	if (Profile->Death.CorpseHoldTime > 0)
		GetWorld()->GetTimerManager().SetTimer(DissolveTimer, this, &ThisClass::BeginDissolve, Profile->Death.CorpseHoldTime, false);
	else BeginDissolve();
}

void UTerArmorVFXComponent::BeginDissolve()
{
	if (DeathPhase != EDeathPhase::Exploded) return;
	DeathPhase = EDeathPhase::Dissolving;
	const float Start = FMath::Max(KINDA_SMALL_NUMBER, GetWorld()->GetTimeSeconds());
	const float Duration = FMath::Max(0.01f, Profile->Death.DissolveDuration);
	for (const auto& Weak : DissolveMeshes)
	{
		USkeletalMeshComponent* Target = Weak.Get();
		if (!Target) continue;
		for (int32 Slot = 0; Slot < Target->GetNumMaterials(); ++Slot)
		{
			UMaterialInterface* Current = Target->GetMaterial(Slot);
			for (const auto& Pair : Profile->Death.Materials)
			{
				UMaterialInterface* Parent = Current;
				while (Parent && Parent != Pair.Intact)
				{
					const UMaterialInstance* Instance = Cast<UMaterialInstance>(Parent);
					Parent = Instance ? Instance->Parent.Get() : nullptr;
				}
				if (Parent && Pair.Dissolving) { Target->SetMaterial(Slot, Pair.Dissolving); break; }
			}
		}
		Target->SetCustomPrimitiveDataFloat(TerArmorPresentation::DissolveStartIndex, Start);
		Target->SetCustomPrimitiveDataFloat(TerArmorPresentation::DissolveDurationIndex, Duration);
	}
	GetWorld()->GetTimerManager().SetTimer(CleanupTimer, this, &ThisClass::FinishDeath, Duration, false);
}

void UTerArmorVFXComponent::FinishDeath()
{
	if (GetOwner()) GetOwner()->Destroy();
}

void UTerArmorVFXComponent::ResetPresentationForReuse()
{
	if (!Profile || !Armor || !GetOwner() || !GetWorld()) return;
	GetWorld()->GetTimerManager().ClearTimer(DeathWatchdog);
	GetWorld()->GetTimerManager().ClearTimer(DissolveTimer);
	GetWorld()->GetTimerManager().ClearTimer(CleanupTimer);
	if (Budget()) Budget()->Unregister(this);
	DeathPhase = EDeathPhase::Alive; bDeathDamage = false;
	GetOwner()->SetActorEnableCollision(bInitialActorCollision);
	if (Mesh)
	{
		Mesh->SetSimulatePhysics(false);
		Mesh->RecreatePhysicsState(); // Restores constraints terminated by BreakConstraint.
		Mesh->SetAllBodiesPhysicsBlendWeight(0.0f);
		Mesh->bBlendPhysics=bInitialBlendPhysics;
		if (Mesh->GetAnimInstance()) Mesh->GetAnimInstance()->ResetDynamics(ETeleportType::ResetPhysics);
	}
	for (const FInitialPrimitiveState& State : InitialPrimitives)
	{
		UPrimitiveComponent* Primitive = State.Component.Get();
		if (!Primitive) continue;
		Primitive->SetSimulatePhysics(false);
		if (State.Parent.IsValid())
		{
			Primitive->AttachToComponent(State.Parent.Get(), FAttachmentTransformRules::KeepRelativeTransform, State.Socket);
			Primitive->SetRelativeTransform(State.RelativeTransform);
		}
		Primitive->SetCollisionProfileName(State.CollisionProfile);
		Primitive->SetCollisionResponseToChannels(State.Responses);
		Primitive->SetCollisionEnabled(State.Collision);
	}
	for (const auto& Weak : DissolveMeshes)
	{
		if (!Weak.IsValid()) continue;
		for (int32 Slot = 0; Slot < Weak->GetNumMaterials(); ++Slot)
			for (const auto& Pair : Profile->Death.Materials)
				if (Weak->GetMaterial(Slot) == Pair.Dissolving) Weak->SetMaterial(Slot, Pair.Intact);
		Weak->SetCustomPrimitiveDataFloat(TerArmorPresentation::DissolveStartIndex, 0);
		Weak->SetCustomPrimitiveDataFloat(TerArmorPresentation::DissolveDurationIndex, 1);
	}
	for (int32 Index = 0; Index < Profile->Parts.Num(); ++Index)
	{
		FBossArmorEntryState State;
		if (Armor->GetArmorEntryState(Profile->Parts[Index].EntryId, State))
			UpdatePart(Index, State.MaxArmor > 0 && State.CurrentArmor <= 0, false);
	}
}

void UTerArmorVFXComponent::RefreshEditorPreview()
{
#if WITH_EDITOR
	if (!Profile || !GetOwner() || !GetWorld() || GetWorld()->IsGameWorld()) return;
	USkeletalMeshComponent* PreviewMesh = ResolveMesh();
	if (!PreviewMesh) return;
	for (const auto& Part : Profile->Parts)
	{
		if (!PreviewMesh->DoesSocketExist(Part.Break.SocketName)) continue;
		const FName MarkerName(*(TEXT("ArmorBreakVFX_") + Part.EntryId.ToString()));
		UArrowComponent* Marker = FindObjectFast<UArrowComponent>(GetOwner(), MarkerName);
		if (!Marker) continue;
		Marker->AttachToComponent(PreviewMesh, FAttachmentTransformRules::KeepRelativeTransform, Part.Break.SocketName);
		Marker->SetRelativeTransform(Part.Break.Offset);
		if (Profile->Effects)
		{
			const FName PreviewName(*(TEXT("ArmorBreakPreview_") + Part.EntryId.ToString()));
			if (UNiagaraComponent* Preview = FindObjectFast<UNiagaraComponent>(GetOwner(), PreviewName))
			{
				Preview->SetAsset(Profile->Effects->BreakEffect.System);
			}
		}
	}
#endif
}
