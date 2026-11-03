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
const FName ArmorVisualTag(TEXT("ArmorVisual"));
const FName CorpseDissolveTag(TEXT("CorpseDissolve"));
const FName DeathWeaponTag(TEXT("ArmorDeathWeapon"));
const FName RetainedRemnantName(TEXT("ArmorRemnant_Body"));

void ApplyParameters(UNiagaraComponent* Component, const FTerArmorVFXEffect& Effect)
{
	for (const auto& Parameter : Effect.FloatParameters)
	{
		Component->SetVariableFloat(Parameter.Key, Parameter.Value);
	}
	for (const auto& Parameter : Effect.ColorParameters)
	{
		Component->SetVariableLinearColor(Parameter.Key, Parameter.Value);
	}
}
}

UTerArmorVFXComponent::UTerArmorVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

USkeletalMeshComponent* UTerArmorVFXComponent::ResolveMesh() const
{
	const AActor* Owner = GetOwner();
	if (const ACharacter* Character = Cast<ACharacter>(Owner))
	{
		return Character->GetMesh();
	}
	return Owner ? Owner->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
}

void UTerArmorVFXComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!Profile || !GetOwner())
	{
		return;
	}
	Mesh = ResolveMesh();
	Armor = GetOwner()->FindComponentByClass<UBossArmorComponent>();
	if (!Mesh || !Armor)
	{
		return;
	}
	CachePresentationMeshes();

	Combat = GetOwner()->FindComponentByClass<UTerCombatComponent>();
	if (Combat && Profile->PresentationVersion == TerArmorPresentation::DataVersion)
	{
		const TArray<TObjectPtr<UAnimMontage>>& Alternates = Profile->Death.AlternateMontages;
		const int32 Pick = FMath::RandRange(0, Alternates.Num());
		DeathMontage = Pick > 0 && Alternates[Pick - 1] ? Alternates[Pick - 1].Get() : Profile->Death.Montage.Get();
		// The owner may initialize its ability system after this BeginPlay, which clears overrides.
		CombatInitializedHandle = Combat->OnAbilitySystemInitialized.AddUObject(this, &ThisClass::ApplyDeathMontageOverride);
		ApplyDeathMontageOverride();
		Combat->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleCombatReaction);
	}

	RuntimeParts.SetNum(Profile->Parts.Num());
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(GetOwner());
	for (int32 Index = 0; Index < Profile->Parts.Num(); ++Index)
	{
		for (USkeletalMeshComponent* Visual : Meshes)
		{
			if (Visual->ComponentHasTag(ArmorVisualTag) && Visual->ComponentHasTag(Profile->Parts[Index].EntryId))
			{
				RuntimeParts[Index].Visuals.Add(Visual);
			}
		}
	}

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

void UTerArmorVFXComponent::ApplyDeathMontageOverride()
{
	if (Combat && Profile)
	{
		Combat->SetReactionMontageOverride(ETerCombatReaction::Death, DeathMontage);
	}
}

void UTerArmorVFXComponent::HandleArmorChanged(FName EntryId, float CurrentArmor, float MaxArmor)
{
	if (!Profile)
	{
		return;
	}
	for (int32 Index = 0; Index < Profile->Parts.Num(); ++Index)
	{
		if (Profile->Parts[Index].EntryId == EntryId)
		{
			UpdatePart(Index, MaxArmor > 0.0f && CurrentArmor <= 0.0f, true);
			break;
		}
	}
}

void UTerArmorVFXComponent::UpdatePart(int32 Index, bool bBroken, bool bAllowBreakBurst)
{
	if (!RuntimeParts.IsValidIndex(Index))
	{
		return;
	}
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
	UTerArmorPresentationSubsystem* Presentation = Budget();
	if (bSpawnPieces && Mesh && Presentation && GetOwner())
	{
		FBox Bounds(ForceInit);
		for (const auto& Weak : RuntimeParts[Index].Visuals)
		{
			if (Weak.IsValid())
			{
				Bounds += Weak->Bounds.GetBox();
			}
		}
		Presentation->SpawnDebris(Profile->Parts[Index].Debris, Mesh,
			Bounds.IsValid ? Bounds.GetCenter() : GetOwner()->GetActorLocation(), GetOwner()->GetVelocity(),
			Profile->bKeepRemainsUntilLevelUnload);
	}
	for (const auto& Weak : RuntimeParts[Index].Visuals)
	{
		if (USkeletalMeshComponent* Visual = Weak.Get())
		{
			Visual->SetVisibility(!bBroken);
		}
	}
}

void UTerArmorVFXComponent::RefreshDamageRegistration()
{
	UTerArmorPresentationSubsystem* Presentation = Budget();
	if (!Presentation || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const bool bWanted = !bRemainsSettled && (bDeathDamage || bShowDamageWhileIntact
		|| RuntimeParts.ContainsByPredicate([](const FTerArmorVFXRuntimePart& Part) { return Part.bBroken; }));
	Presentation->UpdateDamageSource(this, bWanted);
}

void UTerArmorVFXComponent::SetDamageBudgetGranted(bool bGranted)
{
	bDamageBudgetGranted = bGranted;
	for (int32 Index = 0; Index < RuntimeParts.Num(); ++Index)
	{
		SetDamageShown(Index, bGranted && (RuntimeParts[Index].bBroken || bShowDamageWhileIntact || bDeathDamage));
	}
}

UNiagaraComponent* UTerArmorVFXComponent::SpawnAttached(
	const FTerArmorVFXEffect& Effect, const FTerArmorVFXAttachment& Attachment)
{
	if (!Effect.System || !Mesh || !Mesh->DoesSocketExist(Attachment.SocketName))
	{
		return nullptr;
	}
	UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAttached(Effect.System, Mesh,
		Attachment.SocketName, Attachment.Offset.GetLocation(), Attachment.Offset.Rotator(),
		EAttachLocation::KeepRelativeOffset, false, false, ENCPoolMethod::ManualRelease, true);
	if (!Component)
	{
		return nullptr;
	}
	Component->SetRelativeScale3D(Attachment.Offset.GetScale3D());
	ApplyParameters(Component, Effect);
	Component->Activate(true);
	return Component;
}

void UTerArmorVFXComponent::SetDamageShown(int32 Index, bool bShow)
{
	if (!Profile || !Profile->Effects || !RuntimeParts.IsValidIndex(Index))
	{
		return;
	}
	FTerArmorVFXRuntimePart& Runtime = RuntimeParts[Index];
	if (Runtime.bDamageShown == bShow && (!bShow || (IsValid(Runtime.Smoke) && IsValid(Runtime.Sparks))))
	{
		return;
	}
	Runtime.bDamageShown = bShow;
	if (!bShow)
	{
		ReleaseDamageComponent(Runtime.Smoke, !bDamageBudgetGranted);
		ReleaseDamageComponent(Runtime.Sparks, !bDamageBudgetGranted);
		return;
	}
	const FTerArmorVFXPart& Part = Profile->Parts[Index];
	if (IsValid(Runtime.Smoke))
	{
		Runtime.Smoke->Activate(true);
	}
	else
	{
		Runtime.Smoke = SpawnAttached(Profile->Effects->SmokeEffect, Part.Smoke);
	}
	if (IsValid(Runtime.Sparks))
	{
		Runtime.Sparks->Activate(true);
	}
	else
	{
		Runtime.Sparks = SpawnAttached(Profile->Effects->SparksEffect, Part.Sparks);
	}
}

void UTerArmorVFXComponent::SpawnBreak(const FTerArmorVFXPart& Part)
{
	UTerArmorPresentationSubsystem* Presentation = Budget();
	if (!Presentation || !Profile || !Profile->Effects || !Mesh || !Mesh->DoesSocketExist(Part.Break.SocketName))
	{
		return;
	}
	const FTerArmorVFXEffect& Effect = Profile->Effects->BreakEffect;
	if (!Effect.System)
	{
		return;
	}
	const FTransform Transform = Part.Break.Offset * Mesh->GetSocketTransform(Part.Break.SocketName);
	if (UNiagaraComponent* Component = Presentation->SpawnBurst(Effect.System, Transform, ETerArmorBurstPriority::Break))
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
		if (bImmediate)
		{
			Component->DeactivateImmediate();
		}
		// ManualRelease itself deactivates and waits for living particles to complete.
		Component->ReleaseToPool();
	}
	Component = nullptr;
}

void UTerArmorVFXComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Armor)
	{
		Armor->OnArmorEntryChanged.RemoveDynamic(this, &ThisClass::HandleArmorChanged);
	}
	if (Combat)
	{
		Combat->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleCombatReaction);
		Combat->OnAbilitySystemInitialized.Remove(CombatInitializedHandle);
	}
	GetWorld()->GetTimerManager().ClearTimer(DeathWatchdog);
	GetWorld()->GetTimerManager().ClearTimer(DissolveTimer);
	GetWorld()->GetTimerManager().ClearTimer(CleanupTimer);
	if (UTerArmorPresentationSubsystem* Presentation = Budget())
	{
		Presentation->Unregister(this);
	}
	for (FTerArmorVFXRuntimePart& Part : RuntimeParts)
	{
		ReleaseDamageComponent(Part.Smoke, true);
		ReleaseDamageComponent(Part.Sparks, true);
	}
	RuntimeParts.Reset();
	Super::EndPlay(EndPlayReason);
}

void UTerArmorVFXComponent::CachePresentationMeshes()
{
	bInitialActorCollision = GetOwner()->GetActorEnableCollision();
	bInitialBlendPhysics = Mesh->bBlendPhysics;
	TInlineComponentArray<UPrimitiveComponent*> Primitives(GetOwner());
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		FInitialPrimitiveState& State = InitialPrimitives.AddDefaulted_GetRef();
		State.Component = Primitive;
		State.Parent = Primitive->GetAttachParent();
		State.Socket = Primitive->GetAttachSocketName();
		State.RelativeTransform = Primitive->GetRelativeTransform();
		State.CollisionProfile = Primitive->GetCollisionProfileName();
		State.Responses = Primitive->GetCollisionResponseToChannels();
		State.Collision = Primitive->GetCollisionEnabled();
		State.ObjectType = Primitive->GetCollisionObjectType();

		USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(Primitive);
		if (!Skeletal)
		{
			continue;
		}
		// Migration shim for placed instances saved before the optimization bake; remove once those maps are resaved.
		if (Skeletal->GetFName() == RetainedRemnantName && Profile->RetainedMesh)
		{
			Skeletal->SetSkeletalMeshAsset(Profile->RetainedMesh);
		}
		if (Skeletal->ComponentHasTag(CorpseDissolveTag))
		{
			// Normalizes old placed-instance overrides without changing unrelated weapon materials.
			for (int32 Slot = 0; Slot < Skeletal->GetNumMaterials(); ++Slot)
			{
				for (const FTerArmorDissolveMaterial& Pair : Profile->Death.Materials)
				{
					if (Skeletal->GetMaterial(Slot) == Pair.Dissolving)
					{
						Skeletal->SetMaterial(Slot, Pair.Intact);
					}
				}
			}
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

void UTerArmorVFXComponent::HandleCombatReaction(FTerCombatReactionResult Result, FVector AttackDirection)
{
	if (Result.Reaction != ETerCombatReaction::Death || DeathPhase != EDeathPhase::Alive)
	{
		return;
	}
	DeathPhase = EDeathPhase::Malfunction;
	bDeathDamage = true;
	RefreshDamageRegistration();
	GetWorld()->GetTimerManager().SetTimer(DeathWatchdog, this, &ThisClass::TriggerDeathExplosion,
		FMath::Max(0.1f, Profile->Death.MaxMalfunctionDuration), false);
}

void UTerArmorVFXComponent::TriggerDeathExplosion()
{
	if (DeathPhase != EDeathPhase::Malfunction || !Mesh || !GetOwner())
	{
		return;
	}
	DeathPhase = EDeathPhase::Exploded;
	GetWorld()->GetTimerManager().ClearTimer(DeathWatchdog);
	UTerArmorPresentationSubsystem* Presentation = GetNetMode() != NM_DedicatedServer ? Budget() : nullptr;
	if (GetNetMode() != NM_DedicatedServer)
	{
		// Death disabled actor collision; ragdoll and dropped weapons need it back, nothing else does.
		GetOwner()->SetActorEnableCollision(true);
		for (const FInitialPrimitiveState& State : InitialPrimitives)
		{
			UPrimitiveComponent* Primitive = State.Component.Get();
			if (!Primitive || Primitive == Mesh)
			{
				continue;
			}
			if (!Primitive->ComponentHasTag(DeathWeaponTag))
			{
				Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				continue;
			}
			Primitive->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
			Primitive->SetCollisionObjectType(ECC_PhysicsBody);
			Primitive->SetCollisionResponseToAllChannels(ECR_Ignore);
			Primitive->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
			Primitive->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
			Primitive->SetCollisionResponseToChannel(TerObjectType::Obstacle, ECR_Block);
			Primitive->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
			Primitive->SetSimulatePhysics(true);
		}
		Mesh->SetCollisionProfileName(TEXT("Ragdoll"));
		Mesh->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Mesh->SetCollisionResponseToChannel(TerObjectType::Player, ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(TerObjectType::Enemy, ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		Mesh->SetSimulatePhysics(true);
		Mesh->WakeAllRigidBodies();
		const FTerArmorDeathPresentation& Death = Profile->Death;
		for (const FTerArmorDeathImpulse& Impulse : Death.Impulses)
		{
			Mesh->BreakConstraint(FVector::ZeroVector, Mesh->GetSocketLocation(Impulse.Bone), Impulse.Bone);
			Mesh->AddImpulse(GetOwner()->GetActorTransform().TransformVectorNoScale(Impulse.Velocity), Impulse.Bone, true);
			Mesh->AddAngularImpulseInDegrees(Impulse.AngularVelocity, Impulse.Bone, true);
		}
		Mesh->AddImpulse(FMath::VRandCone(FVector::UpVector, FMath::DegreesToRadians(Death.TorsoConeDegrees)) * Death.TorsoSpeed,
			Death.TorsoBone, true);
		Mesh->AddAngularImpulseInDegrees(FMath::VRand() * Death.TorsoSpin, Death.TorsoBone, true);
		if (Presentation)
		{
			const FTransform ExplosionSocket = Mesh->GetSocketTransform(Death.ExplosionSocket);
			if (Death.ExplosionSound && Presentation->IsInDetailRange(ExplosionSocket.GetLocation()))
			{
				UGameplayStatics::PlaySoundAtLocation(this, Death.ExplosionSound, ExplosionSocket.GetLocation(), Death.ExplosionVolume);
			}
			if (UNiagaraComponent* Explosion = Presentation->SpawnBurst(Death.Explosion,
				Death.ExplosionOffset * ExplosionSocket, ETerArmorBurstPriority::Death))
			{
				Explosion->Activate(true);
			}
		}
	}

	if (Profile->bKeepRemainsUntilLevelUnload)
	{
		// The corpse stays with its level; only its smoke and sparks end after the hold time.
		if (Profile->Death.CorpseHoldTime > 0)
		{
			GetWorld()->GetTimerManager().SetTimer(DissolveTimer, this, &ThisClass::SettleRemains, Profile->Death.CorpseHoldTime, false);
		}
		else
		{
			SettleRemains();
		}
		return;
	}
	if (Profile->Death.CorpseHoldTime > 0)
	{
		GetWorld()->GetTimerManager().SetTimer(DissolveTimer, this, &ThisClass::BeginDissolve, Profile->Death.CorpseHoldTime, false);
	}
	else
	{
		BeginDissolve();
	}
	if (Presentation && IsCorpseHolding())
	{
		Presentation->RegisterCorpse(this);
	}
}

void UTerArmorVFXComponent::TriggerDeathPop(FName Socket, float Scale)
{
	UTerArmorPresentationSubsystem* Presentation = Budget();
	if (DeathPhase != EDeathPhase::Malfunction || !Presentation || !Mesh || !Profile || !Profile->Effects
		|| !Mesh->DoesSocketExist(Socket))
	{
		return;
	}
	const FTerArmorVFXEffect& Effect = Profile->Effects->BreakEffect;
	if (!Effect.System)
	{
		return;
	}
	// Break bursts are authored in the spine's frame (bone +X is up the body), offset down by the burst's own rise.
	const float PopScale = FMath::Max(0.01f, Scale);
	const FQuat Frame = Mesh->GetSocketQuaternion(Profile->Death.ExplosionSocket);
	FTransform Transform(Frame, Mesh->GetSocketLocation(Socket), FVector(PopScale));
	Transform.AddToTranslation(Frame.GetAxisX() * -Profile->Death.PopRisePerScale * PopScale);
	if (UNiagaraComponent* Component = Presentation->SpawnBurst(Effect.System, Transform, ETerArmorBurstPriority::Break))
	{
		ApplyParameters(Component, Effect);
		Component->Activate(true);
	}
}

void UTerArmorVFXComponent::SettleRemains()
{
	// Release while the budget grant still stands so the smoke fades out instead of vanishing.
	for (int32 Index = 0; Index < RuntimeParts.Num(); ++Index)
	{
		SetDamageShown(Index, false);
	}
	bDeathDamage = false;
	bRemainsSettled = true;
	RefreshDamageRegistration();
}

void UTerArmorVFXComponent::ExpireCorpse()
{
	if (DeathPhase != EDeathPhase::Exploded || (Profile && Profile->bKeepRemainsUntilLevelUnload))
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(DissolveTimer);
	BeginDissolve();
}

void UTerArmorVFXComponent::BeginDissolve()
{
	if (DeathPhase != EDeathPhase::Exploded || (Profile && Profile->bKeepRemainsUntilLevelUnload))
	{
		return;
	}
	DeathPhase = EDeathPhase::Dissolving;
	const float Start = FMath::Max(KINDA_SMALL_NUMBER, GetWorld()->GetTimeSeconds());
	const float Duration = FMath::Max(0.01f, Profile->Death.DissolveDuration);
	for (const auto& Weak : DissolveMeshes)
	{
		USkeletalMeshComponent* Target = Weak.Get();
		if (!Target)
		{
			continue;
		}
		for (int32 Slot = 0; Slot < Target->GetNumMaterials(); ++Slot)
		{
			UMaterialInterface* Current = Target->GetMaterial(Slot);
			for (const FTerArmorDissolveMaterial& Pair : Profile->Death.Materials)
			{
				UMaterialInterface* Parent = Current;
				while (Parent && Parent != Pair.Intact)
				{
					const UMaterialInstance* Instance = Cast<UMaterialInstance>(Parent);
					Parent = Instance ? Instance->Parent.Get() : nullptr;
				}
				if (Parent && Pair.Dissolving)
				{
					Target->SetMaterial(Slot, Pair.Dissolving);
					break;
				}
			}
		}
		Target->SetCustomPrimitiveDataFloat(TerArmorPresentation::DissolveStartIndex, Start);
		Target->SetCustomPrimitiveDataFloat(TerArmorPresentation::DissolveDurationIndex, Duration);
	}
	GetWorld()->GetTimerManager().SetTimer(CleanupTimer, this, &ThisClass::FinishDeath, Duration, false);
}

void UTerArmorVFXComponent::FinishDeath()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	if (OnDeathPresentationFinished.IsBound())
	{
		OnDeathPresentationFinished.Broadcast(Owner);
	}
	else
	{
		Owner->Destroy();
	}
}

void UTerArmorVFXComponent::ResetPresentationForReuse()
{
	if (!Profile || !Armor || !GetOwner() || !GetWorld())
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(DeathWatchdog);
	GetWorld()->GetTimerManager().ClearTimer(DissolveTimer);
	GetWorld()->GetTimerManager().ClearTimer(CleanupTimer);
	if (UTerArmorPresentationSubsystem* Presentation = Budget())
	{
		Presentation->Unregister(this);
	}
	DeathPhase = EDeathPhase::Alive;
	bDeathDamage = false;
	bRemainsSettled = false;
	GetOwner()->SetActorEnableCollision(bInitialActorCollision);
	if (Mesh)
	{
		Mesh->SetSimulatePhysics(false);
		Mesh->RecreatePhysicsState(); // Restores constraints terminated by BreakConstraint.
		Mesh->SetAllBodiesPhysicsBlendWeight(0.0f);
		Mesh->bBlendPhysics = bInitialBlendPhysics;
		if (Mesh->GetAnimInstance())
		{
			Mesh->GetAnimInstance()->ResetDynamics(ETeleportType::ResetPhysics);
		}
	}
	for (const FInitialPrimitiveState& State : InitialPrimitives)
	{
		UPrimitiveComponent* Primitive = State.Component.Get();
		if (!Primitive)
		{
			continue;
		}
		Primitive->SetSimulatePhysics(false);
		if (State.Parent.IsValid())
		{
			Primitive->AttachToComponent(State.Parent.Get(), FAttachmentTransformRules::KeepRelativeTransform, State.Socket);
			Primitive->SetRelativeTransform(State.RelativeTransform);
		}
		Primitive->SetCollisionProfileName(State.CollisionProfile);
		Primitive->SetCollisionObjectType(State.ObjectType);
		Primitive->SetCollisionResponseToChannels(State.Responses);
		Primitive->SetCollisionEnabled(State.Collision);
	}
	for (const auto& Weak : DissolveMeshes)
	{
		if (!Weak.IsValid())
		{
			continue;
		}
		for (int32 Slot = 0; Slot < Weak->GetNumMaterials(); ++Slot)
		{
			for (const FTerArmorDissolveMaterial& Pair : Profile->Death.Materials)
			{
				if (Weak->GetMaterial(Slot) == Pair.Dissolving)
				{
					Weak->SetMaterial(Slot, Pair.Intact);
				}
			}
		}
		Weak->SetCustomPrimitiveDataFloat(TerArmorPresentation::DissolveStartIndex, 0);
		Weak->SetCustomPrimitiveDataFloat(TerArmorPresentation::DissolveDurationIndex, 1);
	}
	for (int32 Index = 0; Index < Profile->Parts.Num(); ++Index)
	{
		FBossArmorEntryState State;
		if (Armor->GetArmorEntryState(Profile->Parts[Index].EntryId, State))
		{
			UpdatePart(Index, State.MaxArmor > 0 && State.CurrentArmor <= 0, false);
		}
	}
}

void UTerArmorVFXComponent::RefreshEditorPreview()
{
#if WITH_EDITOR
	if (!Profile || !GetOwner() || !GetWorld() || GetWorld()->IsGameWorld())
	{
		return;
	}
	USkeletalMeshComponent* PreviewMesh = ResolveMesh();
	if (!PreviewMesh)
	{
		return;
	}
	for (const FTerArmorVFXPart& Part : Profile->Parts)
	{
		if (!PreviewMesh->DoesSocketExist(Part.Break.SocketName))
		{
			continue;
		}
		const FName MarkerName(*(TEXT("ArmorBreakVFX_") + Part.EntryId.ToString()));
		UArrowComponent* Marker = FindObjectFast<UArrowComponent>(GetOwner(), MarkerName);
		if (!Marker)
		{
			continue;
		}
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
