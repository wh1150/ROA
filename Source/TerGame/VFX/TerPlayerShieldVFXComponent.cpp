#include "VFX/TerPlayerShieldVFXComponent.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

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
	// Starting with a full shield must not count as a restoration.
	bAwaitingFullRestore = false;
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
	bAwaitingFullRestore = false;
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

void UTerPlayerShieldVFXComponent::HandleCombatResolved(const FTerGameplayEffectContext& Context,
	const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution)
{
	// Dodge, perfect guard and unshielded health damage never consume this shield.
	if (!AbilitySystem.IsValid() || Resolution.RegenerativeArmorDamage <= 0.0f) return;
	FVector Direction = -Hit.GetAttackDirection();
	if (const FHitResult* Result = Context.GetHitResult(); Result
		&& (Result->bBlockingHit || Result->GetComponent() || !Result->ImpactPoint.IsNearlyZero()))
	{
		const FVector FromCenter = Result->ImpactPoint - GetShieldCenter();
		if (!FromCenter.IsNearlyZero()) Direction = FromCenter;
	}
	const float Remaining = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const bool bBroken = Remaining <= UE_KINDA_SMALL_NUMBER;
	if (bBroken) bAwaitingFullRestore = true;
	SpawnVisual(bBroken ? ETerShieldVisualEvent::Break : ETerShieldVisualEvent::Impact, Direction);
}

void UTerPlayerShieldVFXComponent::HandleArmorChanged(const FOnAttributeChangeData& Change)
{
	if (Change.OldValue > 0.0f && Change.NewValue <= UE_KINDA_SMALL_NUMBER)
	{
		bAwaitingFullRestore = true;
	}
	if (!bAwaitingFullRestore || !AbilitySystem.IsValid() || Change.NewValue <= Change.OldValue) return;
	const float Maximum = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	if (Maximum > 0.0f && Change.NewValue >= Maximum - UE_KINDA_SMALL_NUMBER)
	{
		bAwaitingFullRestore = false;
		if (AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()) > 0.0f)
		{
			SpawnVisual(ETerShieldVisualEvent::Restore, FVector::ForwardVector);
		}
	}
}

void UTerPlayerShieldVFXComponent::PreviewShieldEffect(const ETerShieldVisualEvent Event, const FVector HitDirection)
{
	SpawnVisual(Event, HitDirection);
}

void UTerPlayerShieldVFXComponent::SpawnVisual(const ETerShieldVisualEvent Event, const FVector& Direction)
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
		// Briefly retain the authored local shell around the circular shatter reaction.
		SpawnVisual(ETerShieldVisualEvent::Impact, Direction);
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
	Component->SetWorldLocationAndRotation(Visual.Origin, FRotator::ZeroRotator);
	Component->SetWorldScale3D(FVector(Radius));
	Visual.Material->SetScalarParameterValue(TEXT("ShieldMode"), static_cast<float>(Event));
	Visual.Material->SetScalarParameterValue(TEXT("ShieldEventDuration"), Visual.Duration);
	Visual.Material->SetVectorParameterValue(TEXT("ShieldCenter"), FLinearColor(Visual.Origin));
	Visual.Material->SetVectorParameterValue(TEXT("ShieldHitDirection"), FLinearColor(Visual.Direction));
	Visual.Material->SetVectorParameterValue(TEXT("ShieldHitPosition"), FLinearColor(Visual.Origin + Visual.Direction * Radius));
	UpdateVisual(Visual);
	Component->SetVisibility(true);
	Component->Activate(true);
	SetComponentTickEnabled(true);
}

void UTerPlayerShieldVFXComponent::UpdateVisual(FTerActiveShieldVisual& Visual)
{
	static const FName HitPositionName(TEXT("ShieldHitPosition"));
	static const FName CenterName(TEXT("ShieldCenter"));
	// Detached fragments keep the impact's world origin; hit and restore shells follow translation.
	const FVector Center = Visual.Event == ETerShieldVisualEvent::Break ? Visual.Origin : GetShieldCenter();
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
