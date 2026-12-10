#include "VFX/TerArmorVFXComponent.h"

#include "AbilitySystem/TerCharacterAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Boss/TerBossArmorComponent.h"
#include "Components/ArrowComponent.h"
#include "AI/Combat/TerAIHurtboxComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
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
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "TimerManager.h"
#include "VFX/TerArmorPresentationSubsystem.h"
#include "VFX/TerArmorVFXProfile.h"
#include "VFX/TerAnimNotify_ArmorDeathExplosion.h"

namespace
{
const FName ArmorVisualTag(TEXT("ArmorVisual"));
const FName CorpseDissolveTag(TEXT("CorpseDissolve"));
const FName DeathWeaponTag(TEXT("ArmorDeathWeapon"));
const FName RetainedRemnantName(TEXT("ArmorRemnant_Body"));
const FName SheathBone(TEXT("pelvis"));
// cm/s; reuse recreates the physics state, which restores the asset's own value.
constexpr float RigorDepenetrationSpeed = 30.0f;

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
	if (Profile->bHealthDriven || (Profile->Effects && Profile->Effects->CriticalEmbersEffect.System))
	{
		HealthSource = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	}
	if (!Profile->bHealthDriven)
	{
		Armor = GetOwner()->FindComponentByClass<UBossArmorComponent>();
	}
	if (!Mesh || (!Armor && !HealthSource))
	{
		return;
	}
	CachePresentationMeshes();

	Combat = GetOwner()->FindComponentByClass<UTerCombatComponent>();
	// Health-driven profiles are not baked; they opt into death presentation by naming a montage.
	if (Combat && (Profile->bHealthDriven ? Profile->Death.Montage != nullptr
		: Profile->PresentationVersion == TerArmorPresentation::DataVersion))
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

	if (HealthSource)
	{
		HealthChangedHandle = HealthSource->GetGameplayAttributeValueChangeDelegate(
			UTerCharacterAttributeSet::GetHealthAttribute()).AddUObject(this, &ThisClass::HandleHealthChanged);
		MaxHealthChangedHandle = HealthSource->GetGameplayAttributeValueChangeDelegate(
			UTerCharacterAttributeSet::GetMaxHealthAttribute()).AddUObject(this, &ThisClass::HandleHealthChanged);
		HandleHealthChanged(FOnAttributeChangeData());
	}
	if (Profile->bHealthDriven || !Armor) return;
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

void UTerArmorVFXComponent::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (!Timers.TimerExists(HealthRefreshTimer))
	{
		HealthRefreshTimer = Timers.SetTimerForNextTick(this, &ThisClass::RefreshHealthParts);
	}
}

void UTerArmorVFXComponent::RefreshHealthParts()
{
	HealthRefreshTimer.Invalidate();
	if (!Profile || !HealthSource)
	{
		return;
	}
	const float MaxHealth = HealthSource->GetNumericAttribute(UTerCharacterAttributeSet::GetMaxHealthAttribute());
	const float Ratio = MaxHealth > 0.0f
		? HealthSource->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()) / MaxHealth : 1.0f;
	const bool bCritical = Ratio > 0.0f && Ratio <= 0.2f && DeathPhase == EDeathPhase::Alive;
	if (bCriticalHealth != bCritical)
	{
		bCriticalHealth = bCritical;
		RefreshDamageRegistration();
		RefreshCriticalEmbers();
	}
	if (!Profile->bHealthDriven) return;
	for (int32 Index = 0; Index < Profile->Parts.Num() && RuntimeParts.IsValidIndex(Index); ++Index)
	{
		const float Threshold = Profile->Parts[Index].HealthThreshold;
		const bool bDamaged = Threshold > 0.0f && Ratio <= Threshold;
		if (!RuntimeParts[Index].bHasArmorState || RuntimeParts[Index].bBroken != bDamaged)
		{
			UpdatePart(Index, bDamaged, false);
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
	const bool bWanted = !bRemainsSettled && (bDeathDamage || bShowDamageWhileIntact || bCriticalHealth
		|| RuntimeParts.ContainsByPredicate([](const FTerArmorVFXRuntimePart& Part) { return Part.bBroken; }));
	Presentation->UpdateDamageSource(this, bWanted);
}

void UTerArmorVFXComponent::SetDamageBudgetGranted(bool bGranted)
{
	bDamageBudgetGranted = bGranted;
	RefreshCriticalEmbers();
	for (int32 Index = 0; Index < RuntimeParts.Num(); ++Index)
	{
		SetDamageShown(Index, bGranted && (RuntimeParts[Index].bBroken || bShowDamageWhileIntact || bDeathDamage));
	}
}

void UTerArmorVFXComponent::RefreshCriticalEmbers()
{
	const bool bShow = bCriticalHealth && bDamageBudgetGranted && DeathPhase == EDeathPhase::Alive
		&& Profile && Profile->Effects && Profile->Effects->CriticalEmbersEffect.System;
	if (!bShow)
	{
		ReleaseDamageComponent(CriticalEmbers, !bDamageBudgetGranted);
		return;
	}
	if (!IsValid(CriticalEmbers))
	{
		static const FName BodyEntry(TEXT("Body"));
		const FTerArmorVFXPart* Body = Profile->Parts.FindByPredicate(
			[](const FTerArmorVFXPart& Part) { return Part.EntryId == BodyEntry; });
		if (Body)
		{
			FTerArmorVFXAttachment Attachment = Body->Sparks;
			// The spark attachment's +Z points out of the torso; start embers at its surface.
			Attachment.Offset.AddToTranslation(Attachment.Offset.GetRotation().GetAxisZ() * 12.0f);
			CriticalEmbers = SpawnAttached(Profile->Effects->CriticalEmbersEffect, Attachment);
		}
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
		GetWorld()->GetTimerManager().ClearTimer(Runtime.TwitchTimer);
		Runtime.TwitchStart = -1.0;
		return;
	}
	if (!GetWorld()->GetTimerManager().TimerExists(Runtime.TwitchTimer))
	{
		ScheduleTwitch(Index);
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

void UTerArmorVFXComponent::ScheduleTwitch(int32 Index)
{
	const FTerArmorVFXPart& Part = Profile->Parts[Index];
	if (Part.TwitchAngle <= 0.0f || Part.TwitchBone.IsNone())
	{
		return;
	}
	const FTerArmorTwitchSettings& Twitch = Profile->Twitch;
	GetWorld()->GetTimerManager().SetTimer(RuntimeParts[Index].TwitchTimer,
		FTimerDelegate::CreateUObject(this, &ThisClass::TriggerTwitch, Index),
		FMath::FRandRange(Twitch.MinInterval, FMath::Max(Twitch.MinInterval, Twitch.MaxInterval)), false);
}

void UTerArmorVFXComponent::TriggerTwitch(int32 Index)
{
	if (!Profile || !RuntimeParts.IsValidIndex(Index) || !RuntimeParts[Index].bDamageShown)
	{
		return;
	}
	// Attacks, hit reactions, turns and death all run as montages; the twitch only plays over locomotion.
	const UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	const bool bBusy = !AnimInstance || AnimInstance->IsAnyMontagePlaying()
		|| DeathPhase != EDeathPhase::Alive || (Combat && (Combat->IsDead() || Combat->IsReacting()));
	if (!bBusy)
	{
		FTerArmorVFXRuntimePart& Runtime = RuntimeParts[Index];
		Runtime.TwitchStart = GetWorld()->GetTimeSeconds();
		Runtime.TwitchSeed = FMath::FRandRange(0.0f, 1000.0f);
	}
	ScheduleTwitch(Index);
}

void UTerArmorVFXComponent::GetActiveTwitches(double Now, TArray<FTerMalfunctionTwitch>& Out) const
{
	if (!Profile)
	{
		return;
	}
	const FTerArmorTwitchSettings& Twitch = Profile->Twitch;
	for (int32 Index = 0; Index < RuntimeParts.Num() && Profile->Parts.IsValidIndex(Index); ++Index)
	{
		const FTerArmorVFXRuntimePart& Runtime = RuntimeParts[Index];
		if (Runtime.TwitchStart >= 0.0 && Now - Runtime.TwitchStart < Twitch.Duration)
		{
			const FTerArmorVFXPart& Part = Profile->Parts[Index];
			Out.Add({ Part.TwitchBone, Runtime.TwitchStart, Twitch.Duration, Twitch.Frequency, Part.TwitchAngle, Runtime.TwitchSeed });
		}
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
	OnDeathAbsorption.Clear();
	GetWorld()->GetTimerManager().ClearTimer(DeathAbsorptionTimer);
	if (Armor)
	{
		Armor->OnArmorEntryChanged.RemoveDynamic(this, &ThisClass::HandleArmorChanged);
	}
	if (HealthSource)
	{
		HealthSource->GetGameplayAttributeValueChangeDelegate(UTerCharacterAttributeSet::GetHealthAttribute())
			.Remove(HealthChangedHandle);
		HealthSource->GetGameplayAttributeValueChangeDelegate(UTerCharacterAttributeSet::GetMaxHealthAttribute())
			.Remove(MaxHealthChangedHandle);
	}
	if (Combat)
	{
		Combat->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleCombatReaction);
		Combat->OnAbilitySystemInitialized.Remove(CombatInitializedHandle);
	}
	GetWorld()->GetTimerManager().ClearTimer(DeathWatchdog);
	GetWorld()->GetTimerManager().ClearTimer(DissolveTimer);
	GetWorld()->GetTimerManager().ClearTimer(CleanupTimer);
	GetWorld()->GetTimerManager().ClearTimer(HealthRefreshTimer);
	GetWorld()->GetTimerManager().ClearTimer(RigorReleaseTimer);
	GetWorld()->GetTimerManager().ClearTimer(RigorVibrationTimer);
	if (bRigorActive && Mesh)
	{
		Mesh->OnComponentHit.RemoveDynamic(this, &ThisClass::HandleRigorHit);
	}
	if (UTerArmorPresentationSubsystem* Presentation = Budget())
	{
		Presentation->Unregister(this);
	}
	for (FTerArmorVFXRuntimePart& Part : RuntimeParts)
	{
		ReleaseDamageComponent(Part.Smoke, true);
		ReleaseDamageComponent(Part.Sparks, true);
		GetWorld()->GetTimerManager().ClearTimer(Part.TwitchTimer);
	}
	RuntimeParts.Reset();
	ReleaseDamageComponent(CriticalEmbers, true);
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
	RefreshCriticalEmbers();
	DeathDirection = AttackDirection;
	bRigorDeath = Profile->Death.bRigor && FMath::FRand() < Profile->Death.RigorChance;
	bDeathDamage = true;
	RefreshDamageRegistration();
	GetWorld()->GetTimerManager().SetTimer(DeathWatchdog, this, &ThisClass::TriggerDeathExplosion,
		FMath::Max(0.1f, Profile->Death.MaxMalfunctionDuration), false);

	// Match the active montage (including sheathed deaths), without moving its explosion or physics cue.
	float TimeToFall = FMath::Max(0.1f, Profile->Death.MaxMalfunctionDuration);
	const UAnimInstance* AnimInstance = Mesh ? Mesh->GetAnimInstance() : nullptr;
	const UAnimMontage* Playing = AnimInstance ? AnimInstance->GetCurrentActiveMontage() : nullptr;
	if (Playing && AnimInstance->Montage_IsPlaying(Playing))
	{
		const float Rate = FMath::Abs(AnimInstance->Montage_GetPlayRate(Playing));
		const float Position = AnimInstance->Montage_GetPosition(Playing);
		if (Rate > UE_KINDA_SMALL_NUMBER)
		{
			if (bRigorDeath)
			{
				TimeToFall = FMath::Max(0.0f, (Playing->GetPlayLength() - Position) / Rate);
			}
			else
			{
				const auto ConsiderCue = [&](float CueTime)
				{
					if (CueTime >= Position) TimeToFall = FMath::Min(TimeToFall, (CueTime - Position) / Rate);
				};
				for (const FAnimNotifyEvent& Event : Playing->Notifies)
					if (Event.Notify && Event.Notify->IsA<UTerAnimNotify_ArmorDeathExplosion>()) ConsiderCue(Event.GetTriggerTime());
				for (const FSlotAnimationTrack& Track : Playing->SlotAnimTracks)
					for (const FAnimSegment& Segment : Track.AnimTrack.AnimSegments)
						if (Segment.AnimPlayRate > UE_KINDA_SMALL_NUMBER)
							if (const UAnimSequenceBase* Anim = Segment.GetAnimReference())
								for (const FAnimNotifyEvent& Event : Anim->Notifies)
									if (Event.Notify && Event.Notify->IsA<UTerAnimNotify_ArmorDeathExplosion>()
										&& Event.GetTriggerTime() >= Segment.AnimStartTime && Event.GetTriggerTime() <= Segment.AnimEndTime)
										ConsiderCue(Segment.StartPos + (Event.GetTriggerTime() - Segment.AnimStartTime) / Segment.AnimPlayRate);
			}
		}
	}
	// A positive timer also lets the kill reward subscribe after the death reaction has finished broadcasting.
	GetWorld()->GetTimerManager().SetTimer(DeathAbsorptionTimer, this, &ThisClass::StartDeathAbsorption,
		FMath::Max(0.01f, TimeToFall - 0.25f), false);
}

void UTerArmorVFXComponent::StartDeathAbsorption()
{
	if (bDeathAbsorptionStarted || DeathPhase != EDeathPhase::Malfunction || !Mesh || !Profile) return;
	bDeathAbsorptionStarted = true;
	GetWorld()->GetTimerManager().ClearTimer(DeathAbsorptionTimer);
	OnDeathAbsorption.Broadcast(Mesh->GetSocketLocation(Profile->Death.ExplosionSocket));
	OnDeathAbsorption.Clear();
}

void UTerArmorVFXComponent::TriggerDeathExplosion()
{
	if (DeathPhase != EDeathPhase::Malfunction || !Mesh || !GetOwner())
	{
		return;
	}
	// A rigor body holds the montage's final pose, so wait out the frames after the explosion notify. A sheathed
	// death plays the combat component's own montage rather than DeathMontage, so use whichever is playing.
	const UAnimInstance* AnimInstance = bRigorDeath ? Mesh->GetAnimInstance() : nullptr;
	const UAnimMontage* Playing = AnimInstance ? AnimInstance->GetCurrentActiveMontage() : nullptr;
	if (Playing && AnimInstance->Montage_IsPlaying(Playing))
	{
		const float Rate = FMath::Abs(AnimInstance->Montage_GetPlayRate(Playing));
		const float Remaining = Rate > UE_KINDA_SMALL_NUMBER
			? (Playing->GetPlayLength() - AnimInstance->Montage_GetPosition(Playing)) / Rate : 0.0f;
		if (Remaining > 0.02f)
		{
			GetWorld()->GetTimerManager().SetTimer(DeathWatchdog, this, &ThisClass::TriggerDeathExplosion, Remaining, false);
			return;
		}
	}
	StartDeathAbsorption(); // Interrupted/shortened montages must not leave the reward presentation waiting.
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
				// Parts the DropWeapon notify already dropped (e.g. the sword sheath) keep falling: NoCollision would
				// destroy their physics body and freeze them in mid-air.
				if (!Primitive->IsSimulatingPhysics())
				{
					Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				}
				continue;
			}
			// A drawn weapon was already dropped by the montage. A sheathed one stays in its sheath, which follows the
			// hip; left on the hand bone it would swing away with the arm once the body is a ragdoll.
			if (bRigorDeath && Primitive->GetAttachParent() == Mesh)
			{
				Primitive->AttachToComponent(Mesh, FAttachmentTransformRules::KeepWorldTransform, SheathBone);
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
		const FTerArmorDeathPresentation& Death = Profile->Death;
		if (bRigorDeath)
		{
			HoldJointsInCurrentPose();
		}
		Mesh->SetSimulatePhysics(true);
		Mesh->WakeAllRigidBodies();
		if (bRigorDeath)
		{
			StartRigorTopple();
		}
		else
		{
			for (const FTerArmorDeathImpulse& Impulse : Death.Impulses)
			{
				Mesh->BreakConstraint(FVector::ZeroVector, Mesh->GetSocketLocation(Impulse.Bone), Impulse.Bone);
				Mesh->AddImpulse(GetOwner()->GetActorTransform().TransformVectorNoScale(Impulse.Velocity), Impulse.Bone, true);
				Mesh->AddAngularImpulseInDegrees(Impulse.AngularVelocity, Impulse.Bone, true);
			}
			Mesh->AddImpulse(FMath::VRandCone(FVector::UpVector, FMath::DegreesToRadians(Death.TorsoConeDegrees)) * Death.TorsoSpeed,
				Death.TorsoBone, true);
			Mesh->AddAngularImpulseInDegrees(FMath::VRand() * Death.TorsoSpin, Death.TorsoBone, true);
		}
		// A rigor fall keeps only the per-part smoke and sparks.
		if (Presentation && !bRigorDeath)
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

void UTerArmorVFXComponent::HoldJointsInCurrentPose()
{
	// A drive pulls its reference frames together, so re-author the parent frame from the bodies'
	// current (animated) transforms first; otherwise the body would be pulled to the physics asset's rest pose.
	// The asset limits stay, now centered on the death pose, so the released body only sags within them.
	const FTerArmorDeathPresentation& Death = Profile->Death;
	RigorJoints.Reset();
	for (int32 Index = 0; Index < Mesh->Constraints.Num(); ++Index)
	{
		FConstraintInstance* Constraint = Mesh->Constraints[Index];
		const FBodyInstance* Child = Constraint ? Mesh->GetBodyInstance(Constraint->ConstraintBone1) : nullptr;
		const FBodyInstance* Parent = Constraint ? Mesh->GetBodyInstance(Constraint->ConstraintBone2) : nullptr;
		if (!Child || !Parent)
		{
			continue;
		}
		FRigorJoint& Joint = RigorJoints.AddDefaulted_GetRef();
		Joint.Index = Index;
		Joint.Drive = Constraint->ProfileInstance.AngularDrive;
		const FTransform JointWorld = Constraint->GetRefFrame(EConstraintFrame::Frame1) * Child->GetUnrealWorldTransform();
		FTransform ParentFrame = JointWorld.GetRelativeTransform(Parent->GetUnrealWorldTransform());
		ParentFrame.RemoveScaling();
		Constraint->SetRefFrame(EConstraintFrame::Frame2, ParentFrame);
		// SLERP needs no locked axis; the walker asset only uses limited joints.
		Constraint->SetAngularDriveMode(EAngularDriveMode::SLERP);
		Constraint->SetAngularDriveAccelerationMode(true);
		Constraint->SetOrientationDriveSLERP(true);
		Constraint->SetAngularVelocityDriveSLERP(true); // Chaos applies SLERP damping only with the velocity drive on.
		Constraint->SetAngularVelocityTarget(FVector::ZeroVector);
		Constraint->SetAngularOrientationTarget(FQuat::Identity);
		Constraint->SetAngularDriveParams(Death.RigorHoldStiffness, Death.RigorHoldDamping, 0.0f);
	}
}

void UTerArmorVFXComponent::VibrateRigorJoints()
{
	const float Angle = Profile ? Profile->Death.RigorVibrationAngle : 0.0f;
	for (const FRigorJoint& Joint : RigorJoints)
	{
		if (FConstraintInstance* Constraint = Mesh && Mesh->Constraints.IsValidIndex(Joint.Index) ? Mesh->Constraints[Joint.Index] : nullptr)
		{
			Constraint->SetAngularOrientationTarget(FRotator(FMath::FRandRange(-Angle, Angle),
				FMath::FRandRange(-Angle, Angle), FMath::FRandRange(-Angle, Angle)).Quaternion());
		}
	}
}

void UTerArmorVFXComponent::StartRigorTopple()
{
	// Rotate the whole held body about its feet so it tips over like a plank instead of buckling.
	FVector Direction = DeathDirection.GetSafeNormal2D();
	if (Direction.IsNearlyZero())
	{
		Direction = -GetOwner()->GetActorForwardVector().GetSafeNormal2D();
	}
	const FVector AngularVelocity = FVector::CrossProduct(FVector::UpVector, Direction)
		* FMath::DegreesToRadians(Profile->Death.RigorToppleSpeed);
	const FVector Origin = Mesh->GetComponentLocation();
	float TopHeight = 0.0f;
	RigorTopBody = INDEX_NONE;
	for (int32 Index = 0; Index < Mesh->Bodies.Num(); ++Index)
	{
		const float Height = Mesh->Bodies[Index] ? static_cast<float>(Mesh->Bodies[Index]->GetCOMPosition().Z - Origin.Z) : 0.0f;
		if (Height > TopHeight)
		{
			TopHeight = Height;
			RigorTopBody = Index;
		}
	}
	RigorTopHeight = TopHeight;
	RigorPivotZ = Origin.Z;
	RigorStartTime = GetWorld()->GetTimeSeconds();
	// Tip over the support furthest along the fall, like a box over its leading edge. Pivoting anywhere behind it
	// (the feet midpoint of a kneeling pose) drives the leading leg into the ground and the rebound lifts the body.
	FVector Pivot = Origin;
	double Lead = -UE_DOUBLE_BIG_NUMBER;
	RigorSupportBones.Reset();
	for (const FBodyInstance* Body : Mesh->Bodies)
	{
		// Feet and shins touch the ground from the start; only contacts higher up mean the body has landed.
		const FVector COM = Body ? Body->GetCOMPosition() : Origin;
		if (Body && Body->BodySetup.IsValid() && COM.Z - Origin.Z < TopHeight * 0.3f)
		{
			RigorSupportBones.Add(Body->BodySetup->BoneName);
			if ((COM - Origin).Dot(Direction) > Lead)
			{
				Lead = (COM - Origin).Dot(Direction);
				Pivot = FVector(COM.X, COM.Y, Origin.Z);
			}
		}
	}
	for (FBodyInstance* Body : Mesh->Bodies)
	{
		// The whole mesh was just set to simulate; velocity on a kinematic body would simply be ignored.
		if (Body)
		{
			// Behind the leading edge a tipping body rises; drop that and let gravity carry it, so nothing is launched.
			FVector Velocity = FVector::CrossProduct(AngularVelocity, Body->GetCOMPosition() - Pivot);
			Velocity.Z = FMath::Min(Velocity.Z, 0.0);
			Body->SetLinearVelocity(Velocity, false);
			// A kneeling pose starts with knees and shins slightly in the ground; push them out gently instead of popping.
			Body->SetMaxDepenetrationVelocity(RigorDepenetrationSpeed);
			Body->SetAngularVelocityInRadians(AngularVelocity, false);
		}
	}

	bRigorActive = true;
	bRigorLanded = false;
	bRigorNotifyWasEnabled = Mesh->BodyInstance.bNotifyRigidBodyCollision;
	Mesh->SetNotifyRigidBodyCollision(true);
	Mesh->OnComponentHit.AddUniqueDynamic(this, &ThisClass::HandleRigorHit);
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.SetTimer(RigorReleaseTimer, this, &ThisClass::BeginRigorSettle, FMath::Max(0.1f, Profile->Death.RigorMaxFallTime), false);
	UpdateRigor();
	Timers.SetTimer(RigorVibrationTimer, this, &ThisClass::UpdateRigor, FMath::Max(0.02f, Profile->Death.RigorVibrationInterval), true);
}

void UTerArmorVFXComponent::UpdateRigor()
{
	// Hit events can miss the landing (only some contacts are reported), so the top body stopping low also counts.
	const FBodyInstance* Top = Mesh && Mesh->Bodies.IsValidIndex(RigorTopBody) ? Mesh->Bodies[RigorTopBody] : nullptr;
	if (!bRigorLanded && Top && GetWorld()->GetTimeSeconds() - RigorStartTime > 0.2
		&& Top->GetCOMPosition().Z - RigorPivotZ < RigorTopHeight * 0.5f && Top->GetUnrealWorldVelocity().Z > -50.0f)
	{
		BeginRigorSettle();
	}
	if (bRigorActive && Profile && Profile->Death.RigorVibrationAngle > 0)
	{
		VibrateRigorJoints();
	}
}

void UTerArmorVFXComponent::HandleRigorHit(UPrimitiveComponent* HitComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	// The dropped weapon and self contacts are not the ground.
	if (OtherActor == GetOwner() || OtherComp == Mesh || RigorSupportBones.Contains(Hit.MyBoneName))
	{
		return;
	}
	BeginRigorSettle();
}

void UTerArmorVFXComponent::BeginRigorSettle()
{
	if (!bRigorActive || bRigorLanded)
	{
		return;
	}
	bRigorLanded = true;
	if (Mesh)
	{
		Mesh->OnComponentHit.RemoveDynamic(this, &ThisClass::HandleRigorHit);
		Mesh->SetNotifyRigidBodyCollision(bRigorNotifyWasEnabled);
	}
	if (Profile && Profile->Death.RigorSettleTime > 0)
	{
		GetWorld()->GetTimerManager().SetTimer(RigorReleaseTimer, this, &ThisClass::ReleaseRigor, Profile->Death.RigorSettleTime, false);
	}
	else
	{
		ReleaseRigor();
	}
}

void UTerArmorVFXComponent::ReleaseRigor()
{
	if (!bRigorActive)
	{
		return;
	}
	bRigorActive = false;
	GetWorld()->GetTimerManager().ClearTimer(RigorReleaseTimer);
	GetWorld()->GetTimerManager().ClearTimer(RigorVibrationTimer);
	if (!Mesh)
	{
		return;
	}
	if (!bRigorLanded)
	{
		Mesh->OnComponentHit.RemoveDynamic(this, &ThisClass::HandleRigorHit);
		Mesh->SetNotifyRigidBodyCollision(bRigorNotifyWasEnabled);
	}
	bRigorLanded = false;
	// The reference frames keep the death pose, so the limp body only sags within the asset's limits.
	for (const FRigorJoint& Joint : RigorJoints)
	{
		if (FConstraintInstance* Constraint = Mesh->Constraints.IsValidIndex(Joint.Index) ? Mesh->Constraints[Joint.Index] : nullptr)
		{
			// Assigning everything but the target, then pushing through the setters, restores the whole asset drive.
			const FRotator HeldTarget = Constraint->ProfileInstance.AngularDrive.OrientationTarget;
			Constraint->ProfileInstance.AngularDrive = Joint.Drive;
			Constraint->ProfileInstance.AngularDrive.OrientationTarget = HeldTarget;
			Constraint->SetAngularDriveMode(Joint.Drive.AngularDriveMode);
			Constraint->SetAngularVelocityTarget(Joint.Drive.AngularVelocityTarget);
			Constraint->SetAngularOrientationTarget(Joint.Drive.OrientationTarget.Quaternion());
		}
	}
	RigorJoints.Reset();
	RigorSupportBones.Reset();
	RigorTopBody = INDEX_NONE;
}

void UTerArmorVFXComponent::TriggerDeathPop(FName Socket, float Scale)
{
	UTerArmorPresentationSubsystem* Presentation = Budget();
	// A rigor fall never bursts; it keeps only the per-part smoke and sparks.
	if (DeathPhase != EDeathPhase::Malfunction || !Presentation || !Mesh || !Profile || !Profile->Effects
		|| bRigorDeath || !Mesh->DoesSocketExist(Socket))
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
	OnDeathAbsorption.Clear();
	bDeathAbsorptionStarted = false;
	if (!Profile || (!Armor && !HealthSource) || !GetOwner() || !GetWorld())
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(DeathAbsorptionTimer);
	GetWorld()->GetTimerManager().ClearTimer(DeathWatchdog);
	GetWorld()->GetTimerManager().ClearTimer(DissolveTimer);
	GetWorld()->GetTimerManager().ClearTimer(CleanupTimer);
	ReleaseRigor(); // Restores the hit-notify flag; the physics state recreated below restores the joints.
	if (UTerArmorPresentationSubsystem* Presentation = Budget())
	{
		Presentation->Unregister(this);
	}
	DeathPhase = EDeathPhase::Alive;
	ReleaseDamageComponent(CriticalEmbers, true);
	bCriticalHealth = false;
	bDeathDamage = false;
	bRigorDeath = false;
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
	if (HealthSource)
	{
		RefreshHealthParts();
	}
	if (Profile->bHealthDriven || !Armor) return;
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
