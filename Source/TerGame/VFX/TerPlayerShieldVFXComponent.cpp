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

namespace
{
	constexpr const TCHAR* SurfaceBreakChipsPath = TEXT("/Game/Ter/VFX/Combat/PlayerShield/NS_TerPlayerShield_BreakChips.NS_TerPlayerShield_BreakChips");
	constexpr float InactiveSurfaceTime = -10000.0f;
	struct FSurfaceContactParameters
	{
		FName Origin;
		FName StartTime;
		FName Guard;
	};
	const FSurfaceContactParameters SurfaceContactParameters[] = {
		{ TEXT("AbsorbOrigin"), TEXT("AbsorbStartTime"), TEXT("IsGuardImpact") },
		{ TEXT("AbsorbOrigin_2"), TEXT("AbsorbStartTime_2"), TEXT("IsGuardImpact_2") },
		{ TEXT("AbsorbOrigin_3"), TEXT("AbsorbStartTime_3"), TEXT("IsGuardImpact_3") },
	};
}

UTerPlayerShieldVFXComponent::UTerPlayerShieldVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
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
	// Starting with a full shield must not count as a restoration.
	bAwaitingRestore = false;
	ArmorChangedHandle = InAbilitySystem->GetGameplayAttributeValueChangeDelegate(
		UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()).AddUObject(this, &ThisClass::HandleArmorChanged);
	InAbilitySystem->GetGameplayAttributeValueChangeDelegate(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute())
		.AddWeakLambda(this, [this](const FOnAttributeChangeData&) { UpdateSurfaceShieldGaugeRatio(); });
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
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()).RemoveAll(this);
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

void UTerPlayerShieldVFXComponent::HandleCombatResolved(const FTerGameplayEffectContext& Context,
	const FTerCombatHitData& Hit, const FTerDamageResolution& Resolution)
{
	if (!AbilitySystem.IsValid() || Resolution.DefenseResult == ETerDamageDefenseResult::Dodged
		|| Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard) return;
	if (!SurfaceOverlayMaterial) return;

	const bool bGuard = Resolution.DefenseResult == ETerDamageDefenseResult::Guarded
		|| Resolution.DefenseResult == ETerDamageDefenseResult::GuardBroken;
	if (!(bGuard && Resolution.bHadRegenerativeArmor) && Resolution.RegenerativeArmorDamage <= 0.0f) return;

	const bool bBreak = Resolution.bHadRegenerativeArmor && Resolution.RegenerativeArmorDamage > 0.0f
		&& AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()) <= UE_KINDA_SMALL_NUMBER;
	const FHitResult* Result = Context.GetHitResult();
	const FVector ImpactDirection = GetImpactDirection(Context, Hit);
	const FVector Location = Result ? (bGuard && !bBreak ? FVector(Result->ImpactPoint) : ResolveHeadShieldImpact(*Result))
		: GetShieldCenter() + ImpactDirection * 30.0f;
	const FVector AttackDirection = Hit.GetAttackDirection().GetSafeNormal(UE_SMALL_NUMBER, -ImpactDirection);
	PlaySurfaceShieldContact(Location, bGuard, bBreak, AttackDirection);
}

void UTerPlayerShieldVFXComponent::HandleArmorChanged(const FOnAttributeChangeData& Change)
{
	UpdateSurfaceShieldGaugeRatio();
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
	bAwaitingRestore = false;
	if (AbilitySystem->GetNumericAttribute(UTerCharacterAttributeSet::GetHealthAttribute()) > 0.0f)
	{
		PlaySurfaceShieldRestore();
		PlayTransition(ETerShieldVisualEvent::Restore);
	}
}

void UTerPlayerShieldVFXComponent::PreviewShieldEffect(const ETerShieldVisualEvent Event, const FVector HitDirection,
	const ETerAttackType, const FGameplayTag)
{
	if (Event == ETerShieldVisualEvent::Break && SurfaceOverlayMaterial && GetOwner())
	{
		const FVector Outward = HitDirection.GetSafeNormal(UE_SMALL_NUMBER, GetOwner()->GetActorForwardVector());
		PlaySurfaceShieldContact(GetShieldCenter() + Outward * 30.0f, false, true, -Outward);
	}
	else if (Event == ETerShieldVisualEvent::Restore)
	{
		PlaySurfaceShieldRestore();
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

void UTerPlayerShieldVFXComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const double Now = GetWorld()->GetTimeSeconds();
	bool bHasSurfaceContacts = false;
	for (int32 Index = 0; Index < SurfaceContactCapacity; ++Index)
	{
		if (SurfaceContacts[Index].EndTime > Now)
		{
			UpdateSurfaceOrigin(Index);
			bHasSurfaceContacts = true;
		}
		else ClearSurfaceContact(Index);
	}
	if (SurfaceMaterial && SurfaceRestoreEndTime > 0.0)
	{
		if (Now >= SurfaceRestoreEndTime)
		{
			SurfaceRestoreEndTime = 0.0;
			SurfaceMaterial->SetScalarParameterValue(TEXT("RestoreStartTime"), -10000.0f);
		}
	}
	if (SurfaceMaterial && (bSurfaceBreaking || SurfaceRestoreEndTime > 0.0)) UpdateSurfaceRadialOrigin();
	if (!bHasSurfaceContacts && SurfaceRestoreEndTime <= 0.0)
	{
		SetSurfaceOverlayActive(false);
		SetComponentTickEnabled(false);
	}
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
			UpdateSurfaceShieldGaugeRatio();
			static_assert(UE_ARRAY_COUNT(SurfaceContactParameters) == MaxSurfaceContacts);
			float UnusedStartTime = 0.0f;
			while (SurfaceContactCapacity < MaxSurfaceContacts && SurfaceMaterial->GetScalarParameterValue(
				FMaterialParameterInfo(SurfaceContactParameters[SurfaceContactCapacity].StartTime), UnusedStartTime))
			{
				++SurfaceContactCapacity;
			}
			for (int32 Index = 0; Index < SurfaceContactCapacity; ++Index)
			{
				SurfaceMaterial->SetScalarParameterValue(SurfaceContactParameters[Index].StartTime, InactiveSurfaceTime);
			}
			SurfaceMaterial->SetScalarParameterValue(TEXT("RestoreStartTime"), -10000.0f);
		}
		FSurfaceMesh& Binding = SurfaceMeshes.AddDefaulted_GetRef();
		Binding.Mesh = Mesh;
		const USkinnedAsset* Asset = Mesh->GetSkinnedAsset();
		if (Mesh->GetOverlayMaterial() == SurfaceOverlayMaterial)
		{
			Binding.Slots.Add({ INDEX_NONE, Mesh->OverlayMaterial != nullptr, Asset && Asset->GetOverlayMaterial() });
		}
		const auto& Overrides = Mesh->GetComponentMaterialSlotsOverlayMaterial();
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (Slots[Index] != SurfaceOverlayMaterial) continue;
			const bool bComponentOverride = Overrides.IsValidIndex(Index) && Overrides[Index] != nullptr;
			const bool bHasAssetDefault = Asset && Asset->GetMaterials().IsValidIndex(Index)
				&& Asset->GetMaterials()[Index].OverlayMaterialInterface != nullptr;
			Binding.Slots.Add({ Index, bComponentOverride, bHasAssetDefault });
		}
		for (const FSurfaceOverlaySlot& Slot : Binding.Slots)
		{
			// A null override falls back to the mesh asset. Keep its existing hidden MID behavior.
			Mesh->SetOverlayMaterial(Slot.bHasAssetDefault ? SurfaceMaterial.Get() : nullptr,
				Slot.Index != INDEX_NONE, Slot.Index);
		}
	}
}

void UTerPlayerShieldVFXComponent::UpdateSurfaceShieldGaugeRatio()
{
	const UAbilitySystemComponent* ASC = AbilitySystem.Get();
	if (!SurfaceMaterial || !ASC) return;

	const float Maximum = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute());
	const float Current = ASC->GetNumericAttribute(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute());
	const float Ratio = Maximum > UE_SMALL_NUMBER ? FMath::Clamp(Current / Maximum, 0.0f, 1.0f) : 0.0f;
	static const FName ShieldGaugeRatio(TEXT("ShieldGaugeRatio"));
	SurfaceMaterial->SetScalarParameterValue(ShieldGaugeRatio, Ratio);
}

void UTerPlayerShieldVFXComponent::SetSurfaceOverlayActive(const bool bActive)
{
	if (bSurfaceOverlayActive == bActive) return;
	bSurfaceOverlayActive = bActive;
	for (const FSurfaceMesh& Binding : SurfaceMeshes)
	{
		USkeletalMeshComponent* Mesh = Binding.Mesh.Get();
		if (!Mesh) continue;
		for (const FSurfaceOverlaySlot& Slot : Binding.Slots)
		{
			if (Slot.bHasAssetDefault) continue;
			const bool bMaterialSlot = Slot.Index != INDEX_NONE;
			UMaterialInterface* Current = Mesh->GetOverlayMaterial(bMaterialSlot, Slot.Index);
			if (Current == (bActive ? nullptr : SurfaceMaterial.Get()))
			{
				Mesh->SetOverlayMaterial(bActive ? SurfaceMaterial.Get() : nullptr, bMaterialSlot, Slot.Index);
			}
		}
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
	for (const FSurfaceMesh& Binding : SurfaceMeshes)
	{
		const USkeletalMeshComponent* Mesh = Binding.Mesh.Get();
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
	const FName Bone = bUseGuardOrigin ? GuardOriginBone : Mesh->FindClosestBone(HitLocation);
	if (!Mesh->DoesSocketExist(Bone)) return;
	const double Start = GetWorld()->GetTimeSeconds();
	int32 Slot = 0;
	if (bBreak || bSurfaceBreaking)
	{
		// The fracture owns the primary slot and replaces the intact shield waves.
		for (int32 Index = 0; Index < SurfaceContactCapacity; ++Index) ClearSurfaceContact(Index);
	}
	else
	{
		for (int32 Index = 0; Index < SurfaceContactCapacity; ++Index)
		{
			if (SurfaceContacts[Index].EndTime <= Start)
			{
				Slot = Index;
				break;
			}
			if (SurfaceContacts[Index].Order < SurfaceContacts[Slot].Order) Slot = Index;
		}
	}
	bSurfaceBreaking = bBreak;
	FSurfaceContact& Contact = SurfaceContacts[Slot];
	Contact.Bone = Bone;
	Contact.BoneOffset = bUseGuardOrigin ? FVector::ZeroVector
		: Mesh->GetSocketTransform(Bone).InverseTransformPosition(HitLocation);
	Contact.Order = ++SurfaceContactOrder;
	UpdateSurfaceOrigin(Slot);
	static const FName ShieldBreakName(TEXT("IsShieldBreak"));
	const FSurfaceContactParameters& Parameters = SurfaceContactParameters[Slot];
	SurfaceMaterial->SetScalarParameterValue(Parameters.Guard, bGuard ? 1.0f : 0.0f);
	SurfaceMaterial->SetScalarParameterValue(ShieldBreakName, bBreak ? 1.0f : 0.0f);
	SurfaceMaterial->SetScalarParameterValue(Parameters.StartTime, Start);
	float Duration = bBreak ? 0.30f : 0.75f;
	SurfaceMaterial->GetScalarParameterValue(
		FMaterialParameterInfo(bBreak ? TEXT("BreakDuration") : TEXT("AbsorbDuration")), Duration);
	Contact.EndTime = Start + FMath::Max(Duration, 0.01f);
	SetSurfaceOverlayActive(true);
	SetComponentTickEnabled(true);
	if (bBreak)
	{
		InitializeSurfaceRadialOrigin(*CastChecked<ACharacter>(GetOwner()));
		SpawnSurfaceBreakChips(HitLocation, AttackDirection);
	}
}

void UTerPlayerShieldVFXComponent::SpawnSurfaceBreakChips(const FVector& Origin, const FVector& AttackDirection)
{
	if (!ShockwaveSystem) return;
	static const FName ArmorMeshName(TEXT("SK_ShieldArmor_RescueLocal"));
	const FSurfaceMesh* ArmorMesh = SurfaceMeshes.FindByPredicate([](const FSurfaceMesh& Binding)
	{
		const USkeletalMeshComponent* Mesh = Binding.Mesh.Get();
		const USkeletalMesh* Asset = Mesh && Mesh->IsVisible() ? Mesh->GetSkeletalMeshAsset() : nullptr;
		return Asset && Asset->GetFName() == ArmorMeshName;
	});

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
	if (ArmorMesh)
	{
		for (const FArmorEdge& Edge : Edges)
		{
			const FVector Point = ArmorMesh->Mesh.Get()->GetSocketTransform(Edge.Bone).TransformPosition(Edge.Offset);
			const double DistanceSquared = FVector::DistSquared(Origin, Point);
			if (DistanceSquared <= FMath::Square(Radius)) Sites.Add({Point, DistanceSquared});
		}
	}
	else
	{
		// Ellie has no separate SchoolGirl armor shell. Follow her posed limbs instead.
		struct FEllieEdge
		{
			FName Mesh;
			FName Bone;
			FName EndBone;
			float Along;
			float SurfaceOffset;
		};
		static const FEllieEdge EllieEdges[] = {
			{ TEXT("SKM_Ellie_Arms"), TEXT("upperarm_l"), TEXT("lowerarm_l"), 0.1f, 6.0f },
			{ TEXT("SKM_Ellie_Arms"), TEXT("upperarm_r"), TEXT("lowerarm_r"), 0.1f, 6.0f },
			{ TEXT("SKM_Ellie_Arms"), TEXT("lowerarm_l"), TEXT("hand_l"), 0.5f, 5.0f },
			{ TEXT("SKM_Ellie_Arms"), TEXT("lowerarm_r"), TEXT("hand_r"), 0.5f, 5.0f },
			{ TEXT("SKM_Ellie_Legs"), TEXT("calf_l"), TEXT("foot_l"), 0.5f, 4.0f },
			{ TEXT("SKM_Ellie_Legs"), TEXT("calf_r"), TEXT("foot_r"), 0.5f, 4.0f },
		};
		for (const FEllieEdge& Edge : EllieEdges)
		{
			const FSurfaceMesh* Binding = SurfaceMeshes.FindByPredicate([&Edge](const FSurfaceMesh& Candidate)
			{
				const USkeletalMeshComponent* Mesh = Candidate.Mesh.Get();
				return Mesh && Mesh->IsVisible() && !Mesh->bHiddenInGame && Mesh->GetSkeletalMeshAsset()
					&& Mesh->GetSkeletalMeshAsset()->GetFName() == Edge.Mesh;
			});
			if (!Binding) continue;
			const USkeletalMeshComponent* Mesh = Binding->Mesh.Get();
			if (!Mesh->DoesSocketExist(Edge.Bone) || !Mesh->DoesSocketExist(Edge.EndBone)) continue;
			const FVector Center = FMath::Lerp(Mesh->GetSocketLocation(Edge.Bone), Mesh->GetSocketLocation(Edge.EndBone), Edge.Along);
			const FVector Outward = (Center - GetShieldCenter()).GetSafeNormal2D();
			const FVector Point = Center + Outward * Edge.SurfaceOffset * Mesh->GetComponentScale().GetAbsMax();
			const double DistanceSquared = FVector::DistSquared(Origin, Point);
			if (DistanceSquared <= FMath::Square(Radius)) Sites.Add({Point, DistanceSquared});
		}
	}
	Sites.Sort([](const FChipSite& Left, const FChipSite& Right) { return Left.DistanceSquared < Right.DistanceSquared; });
	if (Sites.IsEmpty()) return;

	static const FName ShieldGaugeLowColor(TEXT("ShieldGaugeLowColor"));
	static const FName ShieldBreakColor(TEXT("User.ShieldBreakColor"));
	FLinearColor BreakColor = FLinearColor::Transparent;
	if (SurfaceMaterial->GetVectorParameterValue(FMaterialParameterInfo(ShieldGaugeLowColor), BreakColor))
	{
		BreakColor.A = 1.0f;
	}
	for (int32 Index = 0; Index < FMath::Min(2, Sites.Num()); ++Index)
	{
		const FVector Point = Sites[Index].Position;
		const FVector Outward = (Point - GetShieldCenter()).GetSafeNormal2D();
		const FVector Direction = (AttackDirection + Outward * 0.35).GetSafeNormal(UE_SMALL_NUMBER, Outward);
		if (UNiagaraComponent* Chips = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ShockwaveSystem,
			Point + Outward * 2.0, Direction.Rotation(), FVector::OneVector, true, false, ENCPoolMethod::AutoRelease))
		{
			Chips->SetVariableLinearColor(ShieldBreakColor, BreakColor);
			Chips->Activate(true);
		}
	}
}

void UTerPlayerShieldVFXComponent::UpdateSurfaceOrigin(const int32 Index)
{
	if (USkeletalMeshComponent* Mesh = SurfaceAnchorMesh.Get(); SurfaceMaterial && Mesh)
	{
		const FSurfaceContact& Contact = SurfaceContacts[Index];
		const FVector Origin = Mesh->GetSocketTransform(Contact.Bone).TransformPosition(Contact.BoneOffset);
		SurfaceMaterial->SetVectorParameterValue(SurfaceContactParameters[Index].Origin, FLinearColor(Origin));
	}
}

void UTerPlayerShieldVFXComponent::ClearSurfaceContact(const int32 Index)
{
	if (SurfaceContacts[Index].EndTime <= 0.0) return;
	SurfaceContacts[Index].EndTime = 0.0;
	SurfaceMaterial->SetScalarParameterValue(SurfaceContactParameters[Index].StartTime, InactiveSurfaceTime);
	if (Index == 0) bSurfaceBreaking = false;
}

void UTerPlayerShieldVFXComponent::PlaySurfaceShieldRestore()
{
	InitializeSurfaceOverlay();
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!SurfaceMaterial || !Character || !GetWorld()) return;
	InitializeSurfaceRadialOrigin(*Character);
	const float Start = GetWorld()->GetTimeSeconds();
	SurfaceMaterial->SetScalarParameterValue(TEXT("RestoreStartTime"), Start);
	float Duration = 1.0f;
	float Fade = 0.35f;
	SurfaceMaterial->GetScalarParameterValue(FMaterialParameterInfo(TEXT("RestoreDuration")), Duration);
	SurfaceMaterial->GetScalarParameterValue(FMaterialParameterInfo(TEXT("RestoreFadeDuration")), Fade);
	SurfaceRestoreEndTime = Start + FMath::Max(Duration, 0.01f) + FMath::Max(Fade, 0.01f);
	SetSurfaceOverlayActive(true);
	SetComponentTickEnabled(true);
}

void UTerPlayerShieldVFXComponent::InitializeSurfaceRadialOrigin(const ACharacter& Character)
{
	ActiveSurfaceRadialMesh.Reset();
	ActiveSurfaceRadialSocket = RestoreOriginSocket;
	if (!ActiveSurfaceRadialSocket.IsNone())
	{
		if (USkeletalMeshComponent* Anchor = SurfaceAnchorMesh.Get(); Anchor && Anchor->DoesSocketExist(ActiveSurfaceRadialSocket))
		{
			ActiveSurfaceRadialMesh = Anchor;
		}
		else
		{
			// Modular parts can carry sockets that the hidden animation mesh does not have.
			for (const FSurfaceMesh& Binding : SurfaceMeshes)
			{
				if (USkeletalMeshComponent* Mesh = Binding.Mesh.Get(); Mesh && Mesh->DoesSocketExist(ActiveSurfaceRadialSocket))
				{
					ActiveSurfaceRadialMesh = Mesh;
					break;
				}
			}
		}
	}
	const FVector Origin = GetSurfaceRadialOrigin();
	const UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
	double Radius = FVector::Dist(Origin, Capsule->GetComponentLocation()) + Capsule->GetScaledCapsuleHalfHeight();
	// Fit one radius at the start so cloth and armor use the same radial front.
	for (const FSurfaceMesh& Binding : SurfaceMeshes)
	{
		if (const USkeletalMeshComponent* Mesh = Binding.Mesh.Get())
		{
			const FBoxSphereBounds& Bounds = Mesh->Bounds;
			const FVector FurthestCorner = (Bounds.Origin - Origin).GetAbs() + Bounds.BoxExtent;
			Radius = FMath::Max(Radius, FurthestCorner.Size());
		}
	}
	SurfaceRadialRadius = static_cast<float>(FMath::Max(Radius, 1.0));
	UpdateSurfaceRadialOrigin();
}

FVector UTerPlayerShieldVFXComponent::GetSurfaceRadialOrigin() const
{
	if (const USkeletalMeshComponent* Mesh = ActiveSurfaceRadialMesh.Get())
	{
		return Mesh->GetSocketLocation(ActiveSurfaceRadialSocket);
	}
	return GetOwner()->GetActorLocation();
}

void UTerPlayerShieldVFXComponent::UpdateSurfaceRadialOrigin()
{
	static const FName RestoreOriginAndRadius(TEXT("RestoreOriginAndRadius"));
	const FVector Origin = GetSurfaceRadialOrigin();
	SurfaceMaterial->SetVectorParameterValue(RestoreOriginAndRadius,
		FLinearColor(Origin.X, Origin.Y, Origin.Z, SurfaceRadialRadius));
}

void UTerPlayerShieldVFXComponent::ResetSurfaceOverlay()
{
	for (const FSurfaceMesh& Binding : SurfaceMeshes)
	{
		USkeletalMeshComponent* Mesh = Binding.Mesh.Get();
		if (!Mesh) continue;
		for (const FSurfaceOverlaySlot& Slot : Binding.Slots)
		{
			const bool bMaterialSlot = Slot.Index != INDEX_NONE;
			UMaterialInterface* Current = Mesh->GetOverlayMaterial(bMaterialSlot, Slot.Index);
			if (!Current || Current == SurfaceMaterial)
			{
				Mesh->SetOverlayMaterial(Slot.bComponentOverride ? SurfaceOverlayMaterial.Get() : nullptr,
					bMaterialSlot, Slot.Index);
			}
		}
	}
	SurfaceMeshes.Reset();
	SurfaceMaterial = nullptr;
	SurfaceAnchorMesh.Reset();
	for (FSurfaceContact& Contact : SurfaceContacts) Contact = {};
	SurfaceContactOrder = 0;
	SurfaceContactCapacity = 1;
	bSurfaceBreaking = false;
	SurfaceRestoreEndTime = 0.0;
	ActiveSurfaceRadialMesh.Reset();
	ActiveSurfaceRadialSocket = NAME_None;
	SurfaceRadialRadius = 1.0f;
	bSurfaceOverlayActive = false;
}
