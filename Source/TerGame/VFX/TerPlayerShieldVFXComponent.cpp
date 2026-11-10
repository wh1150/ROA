#include "VFX/TerPlayerShieldVFXComponent.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Algo/Find.h"
#include "Camera/Modifier/TerCameraModifier_ShieldTransition.h"
#include "Camera/PlayerCameraManager.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"
#include "VFX/TerShieldHitVFXProfile.h"

namespace
{
	constexpr const TCHAR* SurfaceBreakChipsPath = TEXT("/Game/Ter/VFX/Combat/PlayerShield/NS_TerPlayerShield_BreakChips.NS_TerPlayerShield_BreakChips");
	const FName SurfaceBreakChipsName(TEXT("NS_TerPlayerShield_BreakChips"));
}

UTerPlayerShieldVFXComponent::UTerPlayerShieldVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	ActiveVisuals.Reserve(6);
	InactiveVisuals.Reserve(6);
	ReactionSystem = FSoftObjectPath(TEXT("/Game/Ter/VFX/Combat/Shield/NS_TerShield_Reaction.NS_TerShield_Reaction"));
	ImpactSystem = FSoftObjectPath(TEXT("/Game/Ter/VFX/Combat/Shield/NS_TerShield_NativeHit.NS_TerShield_NativeHit"));
	RestoreSystem = FSoftObjectPath(TEXT("/Game/Ter/VFX/Combat/Shield/NS_TerShield_Restore.NS_TerShield_Restore"));
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> BreakChips(SurfaceBreakChipsPath);
	ShockwaveSystem = BreakChips.Object;
}

void UTerPlayerShieldVFXComponent::InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystem)
{
	if (AbilitySystem.Get() == InAbilitySystem) return;
	UninitializeFromAbilitySystem();
	AbilitySystem = InAbilitySystem;
	if (!InAbilitySystem || !GetOwner()) return;
	if (SurfaceOverlayMaterial && !ShockwaveSystem && GetWorld() && GetWorld()->GetNetMode() != NM_DedicatedServer)
	{
		// Existing blueprints may have serialized a null override for the effect slot.
		ShockwaveSystem = LoadObject<UNiagaraSystem>(nullptr, SurfaceBreakChipsPath);
	}
	InitializeSurfaceOverlay();
	// Resolve geometry at initialization, never synchronously load it for contact placement.
	CachedShieldRadius = 130.0f;
	if (const UNiagaraSystem* System = SurfaceOverlayMaterial ? nullptr : ReactionSystem.LoadSynchronous())
	{
		const FNiagaraVariable Parameter(FNiagaraTypeDefinition::GetUMaterialDef(), TEXT("User.ShieldMaterial"));
		if (const auto* Material = Cast<UMaterialInterface>(System->GetExposedParameters().GetUObject(Parameter)))
		{
			Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("ShieldRadius")), CachedShieldRadius);
		}
	}
	CachedShieldRadius = FMath::Max(30.0f, CachedShieldRadius);
	// Starting with a full shield must not count as a restoration.
	bAwaitingRestore = false;
	ArmorChangedHandle = InAbilitySystem->GetGameplayAttributeValueChangeDelegate(
		UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()).AddUObject(this, &ThisClass::HandleArmorChanged);
	Receiver = GetOwner()->FindComponentByClass<UTerDamageReceiverComponent>();
	if (Receiver.IsValid())
	{
		CombatResolvedHandle = Receiver->OnCombatResolved.AddUObject(this, &ThisClass::HandleCombatResolved);
	}
}

void UTerPlayerShieldVFXComponent::UninitializeFromAbilitySystem()
{
	ResetSurfaceOverlay();
	if (AbilitySystem.IsValid())
	{
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()).Remove(ArmorChangedHandle);
	}
	if (Receiver.IsValid()) Receiver->OnCombatResolved.Remove(CombatResolvedHandle);
	ArmorChangedHandle.Reset();
	CombatResolvedHandle.Reset();
	AbilitySystem.Reset();
	Receiver.Reset();
	bAwaitingRestore = false;
	if (TransitionModifier.IsValid())
	{
		TransitionModifier->FinishEffect();
	}
	TransitionModifier.Reset();
	for (FTerActiveShieldVisual& Visual : ActiveVisuals)
	{
		if (Visual.Component) Visual.Component->DestroyComponent();
	}
	ActiveVisuals.Reset();
	for (FTerActiveShieldVisual& Visual : InactiveVisuals)
	{
		if (Visual.Component) Visual.Component->DestroyComponent();
	}
	InactiveVisuals.Reset();
	SetComponentTickEnabled(false);
}

void UTerPlayerShieldVFXComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UninitializeFromAbilitySystem();
	Super::EndPlay(EndPlayReason);
}

FVector UTerPlayerShieldVFXComponent::GetShieldCenter() const
{
	return GetOwner() ? GetOwner()->GetActorTransform().TransformPositionNoScale(CenterOffset) : FVector::ZeroVector;
}

FVector UTerPlayerShieldVFXComponent::GetImpactDirection(const FTerGameplayEffectContext& Context,
	const FTerCombatHitData& Hit) const
{
	FVector Direction = -Hit.GetAttackDirection();
	if (const FHitResult* Result = Context.GetHitResult(); Result
		&& (Result->bBlockingHit || Result->GetComponent() || !Result->ImpactPoint.IsNearlyZero()))
	{
		const FVector FromCenter = Result->ImpactPoint - GetShieldCenter();
		if (!FromCenter.IsNearlyZero()) Direction = FromCenter;
	}
	return Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
}

FTransform UTerPlayerShieldVFXComponent::GetImpactTransform(const FTerGameplayEffectContext& Context,
	const FTerCombatHitData& Hit) const
{
	const FVector Normal = GetImpactDirection(Context, Hit);
	if (SurfaceOverlayMaterial)
	{
		const FHitResult* Result = Context.GetHitResult();
		return FTransform(Hit.GetAttackDirection().GetSafeNormal(UE_SMALL_NUMBER, -Normal).Rotation(),
			Result ? FVector(Result->ImpactPoint) : GetShieldCenter() + Normal * 30.0f);
	}
	return FTransform(Hit.GetAttackDirection().GetSafeNormal(UE_SMALL_NUMBER, -Normal).Rotation(),
		GetShieldCenter() + Normal * (CachedShieldRadius + 2.0f));
}

void UTerPlayerShieldVFXComponent::HandleCombatResolved(const FTerGameplayEffectContext& Context,
	const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution)
{
	if (!AbilitySystem.IsValid() || Resolution.DefenseResult == ETerDamageDefenseResult::Dodged
		|| Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard) return;
	if (SurfaceOverlayMaterial)
	{
		const bool bGuard = Resolution.DefenseResult == ETerDamageDefenseResult::Guarded
			|| Resolution.DefenseResult == ETerDamageDefenseResult::GuardBroken;
		if ((bGuard && Resolution.bHadRegenerativeArmor) || Resolution.RegenerativeArmorDamage > 0.0f)
		{
			const bool bBreak = Resolution.bHadRegenerativeArmor && Resolution.RegenerativeArmorDamage > 0.0f
				&& AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()) <= UE_KINDA_SMALL_NUMBER;
			const FHitResult* Result = Context.GetHitResult();
			const FVector Location = Result ? (bGuard && !bBreak ? FVector(Result->ImpactPoint)
				: ResolveHeadShieldImpact(*Result))
				: GetShieldCenter() + GetImpactDirection(Context, Hit) * 30.0f;
			const FVector AttackDirection = Hit.GetAttackDirection().GetSafeNormal(
				UE_SMALL_NUMBER, -GetImpactDirection(Context, Hit));
			PlaySurfaceShieldContact(Location, bGuard, bBreak, AttackDirection);
		}
		return;
	}
	const FVector Direction = GetImpactDirection(Context, Hit);
	if (Resolution.bHadRegenerativeArmor && ShockwaveSystem && ShockwaveSystem->GetFName() != SurfaceBreakChipsName && GetWorld()
		&& GetWorld()->GetNetMode() != NM_DedicatedServer)
	{
		const FTransform Contact = GetImpactTransform(Context, Hit);
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ShockwaveSystem, Contact.GetLocation(),
			Direction.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
	if (Resolution.RegenerativeArmorDamage <= 0.0f) return;
	const float Remaining = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const bool bBroken = Remaining <= UE_KINDA_SMALL_NUMBER;
	if (bBroken) bAwaitingRestore = true;
	SpawnVisual(bBroken ? ETerShieldVisualEvent::Break : ETerShieldVisualEvent::Impact, Direction,
		Hit.AttackType, Hit.AttackTag, 1.0f, Hit.GetAttackDirection());
}

void UTerPlayerShieldVFXComponent::HandleArmorChanged(const FOnAttributeChangeData& Change)
{
	if (Change.OldValue > 0.0f && Change.NewValue <= UE_KINDA_SMALL_NUMBER)
	{
		bAwaitingRestore = true;
		if (SurfaceMaterial)
		{
			SurfaceMaterial->SetScalarParameterValue(TEXT("RestoreStartTime"), -10000.0f);
			SurfaceRestoreEndTime = 0.0;
		}
		PlayTransition(ETerShieldVisualEvent::Break);
	}
	if (!bAwaitingRestore || !AbilitySystem.IsValid() || Change.NewValue <= Change.OldValue
		|| Change.NewValue <= UE_KINDA_SMALL_NUMBER) return;
	if (!SurfaceOverlayMaterial)
	{
		const float Maximum = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
		if (Maximum <= 0.0f || Change.NewValue < Maximum - UE_KINDA_SMALL_NUMBER) return;
	}
	bAwaitingRestore = false;
	if (AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()) > 0.0f)
	{
		SpawnVisual(ETerShieldVisualEvent::Restore, FVector::ForwardVector, ETerAttackType::Weak, FGameplayTag());
		PlayTransition(ETerShieldVisualEvent::Restore);
	}
}

void UTerPlayerShieldVFXComponent::PreviewShieldEffect(const ETerShieldVisualEvent Event, const FVector HitDirection,
	const ETerAttackType AttackType, const FGameplayTag AttackTag)
{
	if (Event == ETerShieldVisualEvent::Break && SurfaceOverlayMaterial)
	{
		const FVector Outward = HitDirection.GetSafeNormal(UE_SMALL_NUMBER, GetOwner()->GetActorForwardVector());
		PlaySurfaceShieldContact(GetShieldCenter() + Outward * 30.0f, false, true, -Outward);
	}
	else
	{
		SpawnVisual(Event, HitDirection, AttackType, AttackTag);
	}
	PlayTransition(Event);
}

void UTerPlayerShieldVFXComponent::PlayTransition(const ETerShieldVisualEvent Event)
{
	if (Event == ETerShieldVisualEvent::Impact || !TransitionMaterial)
	{
		return;
	}
	const APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* Player = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!Player || !Player->IsLocalController() || !Player->PlayerCameraManager)
	{
		return;
	}
	// 완료된 modifier는 GC 전까지 유효할 수 있으므로 카메라에 등록된 인스턴스를 확인한다.
	TransitionModifier = Cast<UTerCameraModifier_ShieldTransition>(
		Player->PlayerCameraManager->FindCameraModifierByClass(UTerCameraModifier_ShieldTransition::StaticClass()));
	if (!TransitionModifier.IsValid())
	{
		TransitionModifier = Cast<UTerCameraModifier_ShieldTransition>(
			Player->PlayerCameraManager->AddNewCameraModifier(UTerCameraModifier_ShieldTransition::StaticClass()));
	}
	if (TransitionModifier.IsValid())
	{
		const bool bRestore = Event == ETerShieldVisualEvent::Restore;
		TransitionModifier->Play(TransitionMaterial, bRestore,
			bRestore ? RestoreTransitionDuration : BreakTransitionDuration,
			bRestore ? TransitionFadeOutDuration : BreakFadeOutDuration,
			bRestore ? RestoreProgressCurve.Get() : BreakProgressCurve.Get());
	}
}

bool UTerPlayerShieldVFXComponent::GetImpactHitRadius(const FGameplayTag& AttackTag, const ETerAttackType AttackType,
	float& OutHitRadius) const
{
	const UNiagaraSystem* System = ImpactSystem.LoadSynchronous();
	if (!System) return false;
	const FNiagaraVariable MaterialParameter(FNiagaraTypeDefinition::GetUMaterialDef(), TEXT("User.ShieldMaterial"));
	const UMaterialInterface* ImpactMaterial = Cast<UMaterialInterface>(System->GetExposedParameters().GetUObject(MaterialParameter));
	if (!ImpactMaterial || !ImpactMaterial->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Hit_Radius")), OutHitRadius))
	{
		return false;
	}
	OutHitRadius *= HitProfile ? HitProfile->GetHitRadiusScale(AttackTag, AttackType) : 1.0f;
	return true;
}

void UTerPlayerShieldVFXComponent::SpawnVisual(const ETerShieldVisualEvent Event, const FVector& Direction,
	const ETerAttackType AttackType, const FGameplayTag& AttackTag, const float ImpactHitRadiusMultiplier,
	const FVector& IncomingDirection, const float DurationOverride)
{
	if (SurfaceOverlayMaterial)
	{
		if (Event == ETerShieldVisualEvent::Restore) PlaySurfaceShieldRestore();
		return;
	}
	if (!GetOwner() || !GetWorld() || GetWorld()->GetNetMode() == NM_DedicatedServer) return;
	UNiagaraSystem* System = ReactionSystem.LoadSynchronous();
	if (!System) return;
	// Niagara selects the authored MI. C++ never replaces its presentation settings.
	const FNiagaraVariable MaterialParameter(FNiagaraTypeDefinition::GetUMaterialDef(), TEXT("User.ShieldMaterial"));
	UMaterialInterface* Parent = Cast<UMaterialInterface>(System->GetExposedParameters().GetUObject(MaterialParameter));
	if (!Parent) return;
	UMaterialInterface* Settings = Parent;
	if (Event != ETerShieldVisualEvent::Break)
	{
		// Hit and restore share the original material; break retains its fragment material.
		System = Event == ETerShieldVisualEvent::Restore ? RestoreSystem.LoadSynchronous() : ImpactSystem.LoadSynchronous();
		if (!System) return;
		Parent = Cast<UMaterialInterface>(System->GetExposedParameters().GetUObject(MaterialParameter));
		if (!Parent) return;
		if (Event == ETerShieldVisualEvent::Restore) Settings = Parent;
	}
	float Radius = 130.0f;
	Settings->GetScalarParameterValue(FMaterialParameterInfo(TEXT("ShieldRadius")), Radius);
	Radius = FMath::Max(30.0f, Radius);
	if (Event == ETerShieldVisualEvent::Break)
	{
		// Replace the intact shell; detached fragments from earlier breaks may finish.
		for (int32 Index = ActiveVisuals.Num() - 1; Index >= 0; --Index)
		{
			if (ActiveVisuals[Index].Event == ETerShieldVisualEvent::Break) continue;
			ReleaseVisual(Index);
		}
		// End the break-only impact flash as the authored cracks begin spreading (about 0.05 seconds).
		SpawnVisual(ETerShieldVisualEvent::Impact, Direction, AttackType, AttackTag, BreakImpactHitRadiusMultiplier,
			FVector::ZeroVector, 0.05f);
	}
	// Bound concurrent visual instances.
	if (ActiveVisuals.Num() >= 6)
	{
		ReleaseVisual(0);
	}
	FTerActiveShieldVisual ReusedVisual;
	const int32 PoolIndex = InactiveVisuals.IndexOfByPredicate([System, Parent](const FTerActiveShieldVisual& Candidate)
	{
		return IsValid(Candidate.Component) && Candidate.Component->GetAsset() == System
			&& IsValid(Candidate.Material) && Candidate.Material->Parent == Parent;
	});
	if (PoolIndex != INDEX_NONE)
	{
		ReusedVisual = InactiveVisuals[PoolIndex];
		InactiveVisuals.RemoveAtSwap(PoolIndex);
	}
	else
	{
		ReusedVisual.Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System,
			GetShieldCenter(), FRotator::ZeroRotator, FVector(Radius),
			false, false, ENCPoolMethod::None, false);
		if (!ReusedVisual.Component) return;
		ReusedVisual.Material = UMaterialInstanceDynamic::Create(Parent, this);
		ReusedVisual.Component->SetVariableMaterial(TEXT("User.ShieldMaterial"), ReusedVisual.Material);
	}
	FTerActiveShieldVisual& Visual = ActiveVisuals.Add_GetRef(ReusedVisual);
	UNiagaraComponent* Component = Visual.Component;
	Visual.Age = 0.0f;
	Visual.Duration = 0.0f;
	Visual.Direction = Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	Visual.Origin = GetShieldCenter();
	Visual.Event = Event;
	Visual.Radius = Radius;
	// Read the same MI duration used by the shader solely to schedule cleanup.
	const TCHAR* DurationName = Event == ETerShieldVisualEvent::Break ? TEXT("BreakDuration")
		: Event == ETerShieldVisualEvent::Restore ? TEXT("RestoreDuration") : TEXT("ImpactDuration");
	Settings->GetScalarParameterValue(FMaterialParameterInfo(DurationName), Visual.Duration);
	Visual.Duration = FMath::Max(0.05f, Visual.Duration);
	const float AuthoredDuration = Visual.Duration;
	if (DurationOverride > 0.0f) Visual.Duration = FMath::Max(0.05f, DurationOverride);
	// Match Niagara's material curves to the requested lifetime. Reset playback speed on every pooled reuse.
	Component->SetCustomTimeDilation(AuthoredDuration / Visual.Duration);
	Component->SetWorldLocationAndRotation(Visual.Origin, FRotator::ZeroRotator);
	Component->SetWorldScale3D(FVector(Radius));
	Visual.Material->SetScalarParameterValue(TEXT("ShieldMode"), static_cast<float>(Event));
	Visual.Material->SetScalarParameterValue(TEXT("ShieldEventDuration"), Visual.Duration);
	Visual.Material->SetVectorParameterValue(TEXT("ShieldCenter"), FLinearColor(Visual.Origin));
	Visual.Material->SetVectorParameterValue(TEXT("ShieldHitDirection"), FLinearColor(Visual.Direction));
	Visual.Material->SetVectorParameterValue(TEXT("ShieldHitPosition"), FLinearColor(Visual.Origin + Visual.Direction * Radius));
	if (Event == ETerShieldVisualEvent::Break)
	{
		// Keep detached fragments at the break origin while the remaining shell follows the player.
		Visual.Material->SetVectorParameterValue(TEXT("ShieldBreakOrigin"), FLinearColor(Visual.Origin));
		// Rewrite the incoming direction on each pooled break; hit position remains independent.
		Visual.Material->SetVectorParameterValue(TEXT("ShieldAttackDirection"),
			FLinearColor(IncomingDirection.GetSafeNormal(UE_SMALL_NUMBER, -Visual.Direction)));
	}
	// Pooled MIDs are reused across events, so always rewrite Hit_Radius.
	// Impact: normal hit radius (x multiplier when part of a break). Break: shatter matches the normal hit radius.
	// Restore: the MI's own value.
	{
		static const FName HitRadiusName(TEXT("Hit_Radius"));
		float HitRadius = 0.0f;
		const bool bHasHitRadius = Event == ETerShieldVisualEvent::Restore
			? Parent->GetScalarParameterValue(FMaterialParameterInfo(HitRadiusName), HitRadius)
			: GetImpactHitRadius(AttackTag, AttackType, HitRadius);
		if (bHasHitRadius)
		{
			if (Event == ETerShieldVisualEvent::Impact) HitRadius *= ImpactHitRadiusMultiplier;
			Visual.Material->SetScalarParameterValue(HitRadiusName, HitRadius);
		}
	}
	UpdateVisual(Visual);
	Component->SetVisibility(true);
	Component->Activate(true);
	SetComponentTickEnabled(true);
}

void UTerPlayerShieldVFXComponent::UpdateVisual(FTerActiveShieldVisual& Visual)
{
	static const FName HitPositionName(TEXT("ShieldHitPosition"));
	static const FName CenterName(TEXT("ShieldCenter"));
	// The shell follows the character; the break material offsets detached fragments back to their spawn origin.
	const FVector Center = GetShieldCenter();
	if (!Center.Equals(Visual.Origin, 0.0f))
	{
		Visual.Component->SetWorldLocation(Center);
		if (Visual.Event == ETerShieldVisualEvent::Impact)
		{
			Visual.Material->SetVectorParameterValue(HitPositionName, FLinearColor(Center + Visual.Direction * Visual.Radius));
		}
		else
		{
			Visual.Material->SetVectorParameterValue(CenterName, FLinearColor(Center));
		}
		Visual.Origin = Center;
	}
}

void UTerPlayerShieldVFXComponent::ReleaseVisual(const int32 Index)
{
	FTerActiveShieldVisual Visual = ActiveVisuals[Index];
	ActiveVisuals.RemoveAt(Index);
	if (!IsValid(Visual.Component)) return;
	Visual.Component->DeactivateImmediate();
	Visual.Component->SetVisibility(false);
	if (InactiveVisuals.Num() >= 6)
	{
		if (IsValid(InactiveVisuals[0].Component)) InactiveVisuals[0].Component->DestroyComponent();
		InactiveVisuals.RemoveAt(0);
	}
	InactiveVisuals.Add(Visual);
}

void UTerPlayerShieldVFXComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (SurfaceMaterial && SurfaceEndTime > 0.0)
	{
		if (GetWorld()->GetTimeSeconds() < SurfaceEndTime) UpdateSurfaceOrigin();
		else SurfaceEndTime = 0.0;
	}
	if (SurfaceMaterial && SurfaceRestoreEndTime > 0.0)
	{
		if (GetWorld()->GetTimeSeconds() < SurfaceRestoreEndTime) UpdateSurfaceRestoreBounds();
		else SurfaceRestoreEndTime = 0.0;
	}
	for (int32 Index = ActiveVisuals.Num() - 1; Index >= 0; --Index)
	{
		FTerActiveShieldVisual& Visual = ActiveVisuals[Index];
		Visual.Age += DeltaTime;
		if (!IsValid(Visual.Component) || Visual.Age >= Visual.Duration)
		{
			ReleaseVisual(Index);
			continue;
		}
		UpdateVisual(Visual);
	}
	if (ActiveVisuals.IsEmpty() && SurfaceEndTime <= 0.0 && SurfaceRestoreEndTime <= 0.0) SetComponentTickEnabled(false);
}

void UTerPlayerShieldVFXComponent::InitializeSurfaceOverlay()
{
	if (SurfaceMaterial || !SurfaceOverlayMaterial || !GetOwner() || !GetWorld()
		|| GetWorld()->GetNetMode() == NM_DedicatedServer) return;
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	SurfaceAnchorMesh = Character ? Character->GetMesh() : nullptr;
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(GetOwner());
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		TArray<TObjectPtr<UMaterialInterface>> Slots;
		Mesh->GetMaterialSlotsOverlayMaterial(Slots);
		if (Mesh->GetOverlayMaterial() != SurfaceOverlayMaterial && !Slots.Contains(SurfaceOverlayMaterial)) continue;
		if (!SurfaceMaterial)
		{
			SurfaceMaterial = UMaterialInstanceDynamic::Create(SurfaceOverlayMaterial, this);
			SurfaceMaterial->SetScalarParameterValue(TEXT("AbsorbStartTime"), -10000.0f);
			SurfaceMaterial->SetScalarParameterValue(TEXT("RestoreStartTime"), -10000.0f);
		}
		if (Mesh->GetOverlayMaterial() == SurfaceOverlayMaterial) Mesh->SetOverlayMaterial(SurfaceMaterial);
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (Slots[Index] == SurfaceOverlayMaterial) Mesh->SetOverlayMaterial(SurfaceMaterial, true, Index);
		}
		SurfaceMeshes.Add(Mesh);
	}
}

FVector UTerPlayerShieldVFXComponent::ResolveHeadShieldImpact(const FHitResult& Hit) const
{
	const FVector ImpactPoint = Hit.ImpactPoint;
	const USkeletalMeshComponent* Anchor = SurfaceAnchorMesh.Get();
	if (!Anchor) return ImpactPoint;

	static const FName HeadBone(TEXT("head"));
	const FName HitBone = Hit.BoneName.IsNone() ? Anchor->FindClosestBone(ImpactPoint) : Hit.BoneName;
	if (HitBone != HeadBone && !Anchor->BoneIsChildOf(HitBone, HeadBone)) return ImpactPoint;

	struct FSurfaceSample
	{
		FName Bone;
		FVector BoneOffset;
	};
	// Samples taken from the SchoolGirl meshes near the head, in the space of their driving bones.
	// The torso samples come from its shield-covered body slot, excluding the face and neck slots.
	static const FSurfaceSample Blouse[] = {
		{ TEXT("neck_01"), FVector(0.15, -0.27, -6.42) },
		{ TEXT("upperarm_r"), FVector(5.21, -6.74, 0.33) },
		{ TEXT("neck_01"), FVector(-0.82, -2.78, 6.91) },
		{ TEXT("clavicle_l"), FVector(3.20, 9.28, 2.66) },
		{ TEXT("neck_01"), FVector(-2.17, -4.35, -0.06) },
	};
	static const FSurfaceSample Undershirt[] = {
		{ TEXT("neck_01"), FVector(-1.25, -2.63, 0.09) },
		{ TEXT("upperarm_r"), FVector(4.73, -4.31, -0.50) },
		{ TEXT("upperarm_l"), FVector(-5.39, 4.00, -0.31) },
		{ TEXT("clavicle_r"), FVector(-3.36, -7.36, -3.08) },
		{ TEXT("clavicle_l"), FVector(3.28, 8.51, 2.60) },
	};
	static const FSurfaceSample Torso[] = {
		{ TEXT("clavicle_r"), FVector(0.13, 4.50, -2.06) },
		{ TEXT("spine_05"), FVector(2.88, 8.24, -5.38) },
		{ TEXT("upperarm_r"), FVector(3.83, -3.70, -0.51) },
		{ TEXT("upperarm_l"), FVector(-4.74, 0.53, 1.42) },
		{ TEXT("spine_05"), FVector(2.88, 8.24, 5.38) },
	};
	static const FSurfaceSample Arms[] = {
		{ TEXT("upperarm_r"), FVector(-5.54, -5.66, 2.71) },
		{ TEXT("upperarm_l"), FVector(5.82, 5.33, -0.84) },
		{ TEXT("upperarm_r"), FVector(-6.36, -4.71, 0.42) },
	};
	static const FSurfaceSample Armor[] = {
		{ TEXT("clavicle_l"), FVector(4.98, -7.73, 0.63) },
		{ TEXT("upperarm_r"), FVector(2.23, -1.45, -4.73) },
		{ TEXT("upperarm_l"), FVector(-1.55, 3.65, 3.72) },
		{ TEXT("upperarm_r"), FVector(4.54, 7.69, 4.28) },
		{ TEXT("upperarm_l"), FVector(-1.97, -0.63, 5.16) },
	};
	struct FMeshSurface
	{
		FName AssetName;
		TConstArrayView<FSurfaceSample> Samples;
	};
	static const FMeshSurface Surfaces[] = {
		{ TEXT("SK_Top_2"), Blouse },
		{ TEXT("SK_Top"), Undershirt },
		{ TEXT("SK_Torso"), Torso },
		{ TEXT("Sk_Arms_Cyber"), Arms },
		{ TEXT("SK_ShieldArmor_RescueLocal"), Armor },
	};

	double ClosestDistanceSquared = TNumericLimits<double>::Max();
	FVector ClosestSurfacePoint = ImpactPoint;
	for (const TWeakObjectPtr<USkeletalMeshComponent>& WeakMesh : SurfaceMeshes)
	{
		const USkeletalMeshComponent* Mesh = WeakMesh.Get();
		const USkeletalMesh* Asset = Mesh && Mesh->IsVisible() ? Mesh->GetSkeletalMeshAsset() : nullptr;
		if (!Asset) continue;
		const FMeshSurface* Surface = Algo::FindBy(Surfaces, Asset->GetFName(), &FMeshSurface::AssetName);
		if (!Surface) continue;
		for (const FSurfaceSample& Sample : Surface->Samples)
		{
			const FVector SurfacePoint = Mesh->GetSocketTransform(Sample.Bone).TransformPosition(Sample.BoneOffset);
			const double DistanceSquared = FVector::DistSquared(ImpactPoint, SurfacePoint);
			if (DistanceSquared < ClosestDistanceSquared)
			{
				ClosestDistanceSquared = DistanceSquared;
				ClosestSurfacePoint = SurfacePoint;
			}
		}
	}
	return ClosestSurfacePoint;
}

void UTerPlayerShieldVFXComponent::PlaySurfaceShieldHit(const FVector HitLocation, const bool bGuard)
{
	PlaySurfaceShieldContact(HitLocation, bGuard, false);
}

void UTerPlayerShieldVFXComponent::PlaySurfaceShieldContact(const FVector HitLocation, const bool bGuard, const bool bBreak,
	const FVector& AttackDirection)
{
	InitializeSurfaceOverlay();
	USkeletalMeshComponent* Mesh = SurfaceAnchorMesh.Get();
	if (!SurfaceMaterial || !Mesh || !GetWorld()) return;
	const bool bUseGuardOrigin = bGuard && !bBreak;
	SurfaceAnchorBone = bUseGuardOrigin ? GuardOriginBone : Mesh->FindClosestBone(HitLocation);
	if (!Mesh->DoesSocketExist(SurfaceAnchorBone)) return;
	const FTransform BoneTransform = Mesh->GetSocketTransform(SurfaceAnchorBone);
	SurfaceAnchorOffset = bUseGuardOrigin ? FVector::ZeroVector : BoneTransform.InverseTransformPosition(HitLocation);
	UpdateSurfaceOrigin();
	const float Start = GetWorld()->GetTimeSeconds();
	static const FName GuardImpactName(TEXT("IsGuardImpact"));
	static const FName ShieldBreakName(TEXT("IsShieldBreak"));
	SurfaceMaterial->SetScalarParameterValue(GuardImpactName, bGuard ? 1.0f : 0.0f);
	SurfaceMaterial->SetScalarParameterValue(ShieldBreakName, bBreak ? 1.0f : 0.0f);
	SurfaceMaterial->SetScalarParameterValue(TEXT("AbsorbStartTime"), Start);
	float Duration = bBreak ? 0.30f : 0.75f;
	SurfaceMaterial->GetScalarParameterValue(
		FMaterialParameterInfo(bBreak ? TEXT("BreakDuration") : TEXT("AbsorbDuration")), Duration);
	SurfaceEndTime = Start + FMath::Max(Duration, 0.01f);
	SetComponentTickEnabled(true);
	if (bBreak) SpawnSurfaceBreakChips(HitLocation, AttackDirection);
}

void UTerPlayerShieldVFXComponent::SpawnSurfaceBreakChips(const FVector& Origin, const FVector& AttackDirection)
{
	if (!ShockwaveSystem) return;
	static const FName ArmorMeshName(TEXT("SK_ShieldArmor_RescueLocal"));
	const TWeakObjectPtr<USkeletalMeshComponent>* ArmorMesh = SurfaceMeshes.FindByPredicate([](const auto& WeakMesh)
	{
		const USkeletalMeshComponent* Mesh = WeakMesh.Get();
		const USkeletalMesh* Asset = Mesh && Mesh->IsVisible() ? Mesh->GetSkeletalMeshAsset() : nullptr;
		return Asset && Asset->GetFName() == ArmorMeshName;
	});
	if (!ArmorMesh) return;

	struct FArmorEdge
	{
		FName Bone;
		FVector Offset;
	};
	// Points sampled from the outer shoulders, forearms and shins of the armor mesh in bone space.
	static const FArmorEdge Edges[] = {
		{ TEXT("upperarm_l"), FVector(2.26, -1.65, 5.30) },
		{ TEXT("upperarm_r"), FVector(-2.28, 1.73, -5.37) },
		{ TEXT("lowerarm_l"), FVector(15.59, -0.33, 5.23) },
		{ TEXT("lowerarm_r"), FVector(-14.98, 1.50, -5.28) },
		{ TEXT("calf_l"), FVector(-20.87, 3.71, -4.67) },
		{ TEXT("calf_r"), FVector(20.95, -3.82, 4.93) },
	};
	float Radius = 92.0f;
	SurfaceMaterial->GetScalarParameterValue(FMaterialParameterInfo(TEXT("BreakRadius")), Radius);
	Radius = FMath::Max(Radius, 1.0f);
	struct FChipSite
	{
		FVector Position;
		double DistanceSquared;
	};
	TArray<FChipSite, TInlineAllocator<UE_ARRAY_COUNT(Edges)>> Sites;
	for (const FArmorEdge& Edge : Edges)
	{
		const FVector Point = ArmorMesh->Get()->GetSocketTransform(Edge.Bone).TransformPosition(Edge.Offset);
		const double DistanceSquared = FVector::DistSquared(Origin, Point);
		if (DistanceSquared <= FMath::Square(Radius)) Sites.Add({Point, DistanceSquared});
	}
	Sites.Sort([](const FChipSite& Left, const FChipSite& Right) { return Left.DistanceSquared < Right.DistanceSquared; });
	for (int32 Index = 0; Index < FMath::Min(2, Sites.Num()); ++Index)
	{
		const FVector Point = Sites[Index].Position;
		const FVector Outward = (Point - GetShieldCenter()).GetSafeNormal2D();
		const FVector Direction = (AttackDirection + Outward * 0.35).GetSafeNormal(UE_SMALL_NUMBER, Outward);
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ShockwaveSystem, Point + Outward * 2.0,
			Direction.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
}

void UTerPlayerShieldVFXComponent::UpdateSurfaceOrigin()
{
	if (USkeletalMeshComponent* Mesh = SurfaceAnchorMesh.Get(); SurfaceMaterial && Mesh)
	{
		const FVector Origin = Mesh->GetSocketTransform(SurfaceAnchorBone).TransformPosition(SurfaceAnchorOffset);
		SurfaceMaterial->SetVectorParameterValue(TEXT("AbsorbOrigin"), FLinearColor(Origin));
	}
}

void UTerPlayerShieldVFXComponent::PlaySurfaceShieldRestore()
{
	InitializeSurfaceOverlay();
	if (!SurfaceMaterial || !GetWorld()) return;
	UpdateSurfaceRestoreBounds();
	const float Start = GetWorld()->GetTimeSeconds();
	SurfaceMaterial->SetScalarParameterValue(TEXT("RestoreStartTime"), Start);
	float Duration = 1.0f;
	float Fade = 0.35f;
	SurfaceMaterial->GetScalarParameterValue(FMaterialParameterInfo(TEXT("RestoreDuration")), Duration);
	SurfaceMaterial->GetScalarParameterValue(FMaterialParameterInfo(TEXT("RestoreFadeDuration")), Fade);
	SurfaceRestoreEndTime = Start + FMath::Max(Duration, 0.01f) + FMath::Max(Fade, 0.01f);
	SetComponentTickEnabled(true);
}

void UTerPlayerShieldVFXComponent::UpdateSurfaceRestoreBounds()
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!SurfaceMaterial || !Character) return;
	// One shared capsule-relative height range keeps modular body parts on the same dissolve front.
	const float HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	SurfaceMaterial->SetVectorParameterValue(TEXT("RestoreBounds"),
		FLinearColor(Character->GetActorLocation().Z - HalfHeight, HalfHeight * 2.0f, 0.0f, 0.0f));
}

void UTerPlayerShieldVFXComponent::ResetSurfaceOverlay()
{
	for (const TWeakObjectPtr<USkeletalMeshComponent>& WeakMesh : SurfaceMeshes)
	{
		USkeletalMeshComponent* Mesh = WeakMesh.Get();
		if (!Mesh || !SurfaceMaterial) continue;
		if (Mesh->GetOverlayMaterial() == SurfaceMaterial) Mesh->SetOverlayMaterial(SurfaceOverlayMaterial);
		TArray<TObjectPtr<UMaterialInterface>> Slots;
		Mesh->GetMaterialSlotsOverlayMaterial(Slots);
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (Slots[Index] == SurfaceMaterial) Mesh->SetOverlayMaterial(SurfaceOverlayMaterial, true, Index);
		}
	}
	SurfaceMeshes.Reset();
	SurfaceMaterial = nullptr;
	SurfaceAnchorMesh.Reset();
	SurfaceEndTime = 0.0;
	SurfaceRestoreEndTime = 0.0;
}
