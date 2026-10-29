#include "VFX/TerPlayerShieldVFXComponent.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Camera/Modifier/TerCameraModifier_ShieldTransition.h"
#include "Camera/PlayerCameraManager.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "VFX/TerShieldHitVFXProfile.h"

UTerPlayerShieldVFXComponent::UTerPlayerShieldVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	ActiveVisuals.Reserve(6);
	InactiveVisuals.Reserve(6);
	ReactionSystem = FSoftObjectPath(TEXT("/Game/Ter/VFX/Combat/Shield/NS_TerShield_Reaction.NS_TerShield_Reaction"));
	ImpactSystem = FSoftObjectPath(TEXT("/Game/Ter/VFX/Combat/Shield/NS_TerShield_NativeHit.NS_TerShield_NativeHit"));
	RestoreSystem = FSoftObjectPath(TEXT("/Game/Ter/VFX/Combat/Shield/NS_TerShield_Restore.NS_TerShield_Restore"));
}

void UTerPlayerShieldVFXComponent::InitializeWithAbilitySystem(UAbilitySystemComponent* InAbilitySystem)
{
	if (AbilitySystem.Get() == InAbilitySystem) return;
	UninitializeFromAbilitySystem();
	AbilitySystem = InAbilitySystem;
	if (!InAbilitySystem || !GetOwner()) return;
	// Resolve geometry at initialization, never synchronously load it for contact placement.
	CachedShieldRadius = 130.0f;
	if (const UNiagaraSystem* System = ReactionSystem.LoadSynchronous())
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
	return FTransform(Hit.GetAttackDirection().GetSafeNormal(UE_SMALL_NUMBER, -Normal).Rotation(),
		GetShieldCenter() + Normal * (CachedShieldRadius + 2.0f));
}

void UTerPlayerShieldVFXComponent::HandleCombatResolved(const FTerGameplayEffectContext& Context,
	const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution)
{
	if (!AbilitySystem.IsValid() || Resolution.DefenseResult == ETerDamageDefenseResult::Dodged) return;
	const FVector Direction = GetImpactDirection(Context, Hit);
	if (Resolution.bHadRegenerativeArmor && ShockwaveSystem && GetWorld()
		&& GetWorld()->GetNetMode() != NM_DedicatedServer)
	{
		const FTransform Contact = GetImpactTransform(Context, Hit);
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ShockwaveSystem, Contact.GetLocation(),
			Direction.Rotation(), FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
	// Perfect guard has a contact wave but does not consume/crack the armor shell.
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
		PlayTransition(ETerShieldVisualEvent::Break);
	}
	if (!bAwaitingRestore || !AbilitySystem.IsValid() || Change.NewValue <= Change.OldValue) return;
	// 생성 완료는 최대 쉴드에 도달한 시점이다. 초기 스냅샷과 일반 보충은 재생하지 않는다.
	const float Maximum = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	if (Maximum > 0.0f && Change.NewValue >= Maximum - UE_KINDA_SMALL_NUMBER)
	{
		bAwaitingRestore = false;
		if (AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()) > 0.0f)
		{
			SpawnVisual(ETerShieldVisualEvent::Restore, FVector::ForwardVector, ETerAttackType::Weak, FGameplayTag());
			PlayTransition(ETerShieldVisualEvent::Restore);
		}
	}
}

void UTerPlayerShieldVFXComponent::PreviewShieldEffect(const ETerShieldVisualEvent Event, const FVector HitDirection,
	const ETerAttackType AttackType, const FGameplayTag AttackTag)
{
	SpawnVisual(Event, HitDirection, AttackType, AttackTag);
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
	if (ActiveVisuals.IsEmpty()) SetComponentTickEnabled(false);
}
