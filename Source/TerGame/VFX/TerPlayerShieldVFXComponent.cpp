#include "VFX/TerPlayerShieldVFXComponent.h"

#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"

UTerPlayerShieldVFXComponent::UTerPlayerShieldVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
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
	// Bound visual instances. The native MPC hit position is shared across the world.
	if (ActiveVisuals.Num() >= 6)
	{
		if (ActiveVisuals[0].Component) ActiveVisuals[0].Component->DestroyComponent();
		ActiveVisuals.RemoveAt(0);
	}
	UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), System,
		GetShieldCenter(), FRotator::ZeroRotator, FVector(Radius),
		false, false, ENCPoolMethod::None, false);
	if (!Component) return;
	FTerActiveShieldVisual& Visual = ActiveVisuals.AddDefaulted_GetRef();
	Visual.Component = Component;
	Visual.Material = UMaterialInstanceDynamic::Create(Parent, this);
	Visual.Direction = Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	Visual.Origin = GetShieldCenter();
	Visual.Event = Event;
	Visual.Radius = Radius;
	// Read the same MI duration used by the shader solely to schedule cleanup.
	const TCHAR* DurationName = Event == ETerShieldVisualEvent::Break ? TEXT("BreakDuration")
		: Event == ETerShieldVisualEvent::Restore ? TEXT("RestoreDuration") : TEXT("ImpactDuration");
	Settings->GetScalarParameterValue(FMaterialParameterInfo(DurationName), Visual.Duration);
	Visual.Duration = FMath::Max(0.05f, Visual.Duration);
	if (Event == ETerShieldVisualEvent::Impact)
	{
		UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr,
			TEXT("/Game/Ter/VFX/Combat/Shield/Materials/MPC_Shield.MPC_Shield"));
		if (Collection)
		{
			GetWorld()->GetParameterCollectionInstance(Collection)->SetVectorParameterValue(
				TEXT("ShieldPos"), Visual.Origin + Visual.Direction * Radius);
		}
	}
	UpdateVisual(Visual);
	Component->Activate(true);
	Component->SetVariableMaterial(TEXT("User.ShieldMaterial"), Visual.Material);
	SetComponentTickEnabled(true);
}

void UTerPlayerShieldVFXComponent::UpdateVisual(FTerActiveShieldVisual& Visual)
{
	// Detached fragments keep the impact's world origin; hit and restore shells follow translation.
	const FVector Center = Visual.Event == ETerShieldVisualEvent::Break ? Visual.Origin : GetShieldCenter();
	Visual.Component->SetWorldLocationAndRotation(Center, FRotator::ZeroRotator);
	Visual.Component->SetWorldScale3D(FVector(Visual.Radius));
	Visual.Material->SetScalarParameterValue(TEXT("ShieldMode"), static_cast<float>(Visual.Event));
	if (Visual.Event == ETerShieldVisualEvent::Impact)
	{
		UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr,
			TEXT("/Game/Ter/VFX/Combat/Shield/Materials/MPC_Shield.MPC_Shield"));
		if (Collection)
		{
			GetWorld()->GetParameterCollectionInstance(Collection)->SetVectorParameterValue(
				TEXT("ShieldPos"), Center + Visual.Direction * Visual.Radius);
		}
		float StartTime = 0.1f;
		Visual.Material->Parent->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Hit_Time")), StartTime);
		Visual.Material->SetScalarParameterValue(TEXT("Hit_Time"), StartTime + Visual.Age / Visual.Duration);
		return;
	}
	Visual.Material->SetVectorParameterValue(TEXT("ShieldCenter"), FLinearColor(Center));
	Visual.Material->SetVectorParameterValue(TEXT("ShieldHitDirection"), FLinearColor(Visual.Direction));
	Visual.Material->SetScalarParameterValue(TEXT("ShieldAge"), Visual.Age);
	Visual.Material->SetScalarParameterValue(TEXT("ShieldMode"), static_cast<float>(Visual.Event));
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
			if (IsValid(Visual.Component)) Visual.Component->DestroyComponent();
			ActiveVisuals.RemoveAt(Index);
			continue;
		}
		UpdateVisual(Visual);
	}
	if (ActiveVisuals.IsEmpty()) SetComponentTickEnabled(false);
}
