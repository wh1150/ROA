#include "Character/BodyPart/TerWingMurielAnimInstance.h"

#include "Character/BodyPart/TerWingActor.h"
#include "Character/BodyPart/TerWingFxPointComponent.h"
#include "Character/BodyPart/TerWingMotionData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Player/Component/TerWeaponPresentationComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerWingMuriel, Log, All);

namespace TerWingMuriel
{
	template <typename T>
	T* Load(const TSoftObjectPtr<T>& Ptr)
	{
		return Ptr.IsNull() ? nullptr : Ptr.LoadSynchronous();
	}
}

UTerWingMurielAnimInstance::UTerWingMurielAnimInstance()
{
	// the pose comes from the ABP AnimGraph (UsesAnimGraph): no weapon hinge or body clip tables here
	bEnableSway = false;  // no FABRIK chain on these bones (the parent skips it anyway)
}

const UTerWingMotionData& UTerWingMurielAnimInstance::GetMotionData() const
{
	return MotionData ? *MotionData : *GetDefault<UTerWingMotionData>();
}

void UTerWingMurielAnimInstance::OnSetupExtra()
{
	const UTerWingMotionData& Data = GetMotionData();
	Openness = 0.f;
	HalfProgress = 0.f;
	HalfFullWeight = 1.f;
	BaseState = ETerWingBaseState::Fold;
	LastOpenTarget = ETerWingPoseTarget::Full;
	bWasTargetOpen = false;
	HoldTimeRemaining = 0.f;
	SprintWeight = 0.f;
	VfxState = ETerWingBodyState::Idle;
	ChargePhase = ETerWingChargePhase::None;
	bTrailsActive = false;
	if (CanSpawnVfx())
	{
		LoadedChargeUp = TerWingMuriel::Load(Data.ChargeUpFx);
		LoadedCharging = TerWingMuriel::Load(Data.ChargingFx);
		LoadedCharged = TerWingMuriel::Load(Data.ChargedFx);
		LoadedChargedSmall = TerWingMuriel::Load(Data.ChargedSmallFx);
		LoadedFire = TerWingMuriel::Load(Data.FireFx);
		LoadedFireSmall = TerWingMuriel::Load(Data.FireSmallFx);
		LoadedTravel = TerWingMuriel::Load(Data.TravelFx);
		LoadedTravelSmall = TerWingMuriel::Load(Data.TravelSmallFx);
		LoadedTrail = TerWingMuriel::Load(Data.TrailFx);
	}
	FxPoints.Reset();  // gathered on the first blade effect: the points are built after this instance
	bWarnedNoFxPoints = false;
	const UObject* Fxs[] = {LoadedChargeUp, LoadedCharging, LoadedCharged, LoadedChargedSmall, LoadedFire, LoadedFireSmall,
		LoadedTravel, LoadedTravelSmall, LoadedTrail};
	int32 FxCount = 0;
	for (const UObject* F : Fxs)
	{
		FxCount += F ? 1 : 0;
	}
	UE_LOG(LogTerWingMuriel, Log, TEXT("%s (%s): fx loaded %d/9"), *GetNameSafe(GetClass()), *GetNameSafe(&Data), FxCount);
}

void UTerWingMurielAnimInstance::ReadControlState()
{
	const ATerWingActor* Wing = GetWingActor();
	bCharging = Wing && Wing->BodyState == ETerWingBodyState::Transform;
	bDashing = Wing && Wing->BodyState == ETerWingBodyState::Dash;
}

void UTerWingMurielAnimInstance::ReadFireRule()
{
	// a bFireOnOpen rule (strong attack) starting: one burst once open, unless it is the charged swing whose release clip
	// (Return) has its own Fire
	const ATerWingActor* Wing = GetWingActor();
	const bool bFireRule = Wing && Wing->bFireOnOpen;
	if (bFireRule && !bWasFireRule && BodyState != ETerWingBodyState::Return)
	{
		bFirePending = true;
	}
	if (!bFireRule)
	{
		bFirePending = false;
	}
	bWasFireRule = bFireRule;
}

void UTerWingMurielAnimInstance::UpdateBaseState(const float DeltaSeconds, const ETerWingPoseTarget Target,
	const bool bCloseImmediately)
{
	const UTerWingMotionData& Data = GetMotionData();
	auto Toward = [DeltaSeconds](float& Value, const float Goal, const float Time)
	{
		Value = FMath::FInterpConstantTo(Value, Goal, DeltaSeconds, 1.f / FMath::Max(Time, KINDA_SMALL_NUMBER));
	};

	// close delay: a fold target keeps the last open target for CloseDelay (an interrupted opening finishes first)
	const bool bTargetOpen = Target != ETerWingPoseTarget::Fold;
	if (bTargetOpen)
	{
		LastOpenTarget = Target;
		HoldTimeRemaining = 0.f;
	}
	else if (bWasTargetOpen)
	{
		HoldTimeRemaining = Data.CloseDelay;
	}
	else
	{
		HoldTimeRemaining = FMath::Max(0.f, HoldTimeRemaining - DeltaSeconds);
	}
	if (bCloseImmediately && !bTargetOpen)
	{
		HoldTimeRemaining = 0.f;
	}
	bWasTargetOpen = bTargetOpen;
	const bool bFolded = Openness <= 0.f && HalfProgress <= 0.f;
	const bool bHolding = !bTargetOpen && HoldTimeRemaining > 0.f && !bFolded;
	const ETerWingPoseTarget Effective = bTargetOpen ? Target : (bHolding ? LastOpenTarget : ETerWingPoseTarget::Fold);

	if (Effective == ETerWingPoseTarget::Half)
	{
		if (bFolded)
		{
			HalfFullWeight = 0.f;  // both sides are the fold pose: switch over freely
		}
		if (HalfFullWeight > 0.f)
		{
			// from the full side: the half loop at once under a crossfade
			HalfProgress = 1.f;
			Toward(HalfFullWeight, 0.f, Data.HalfFullBlendTime);
			if (HalfFullWeight <= 0.f)
			{
				Openness = 0.f;
			}
		}
		else
		{
			Toward(HalfProgress, 1.f, Data.HalfOpenTime);
			Openness = 0.f;
		}
	}
	else if (Effective != ETerWingPoseTarget::Fold)
	{
		if (bFolded)
		{
			HalfFullWeight = 1.f;
		}
		if (HalfFullWeight < 1.f)
		{
			// from the half side: the full loop at once under a crossfade
			Openness = 1.f;
			Toward(HalfFullWeight, 1.f, Data.HalfFullBlendTime);
			if (HalfFullWeight >= 1.f)
			{
				HalfProgress = 0.f;
			}
		}
		else
		{
			Toward(Openness, 1.f, Data.OpenTime);
			HalfProgress = 0.f;
		}
	}
	else
	{
		// fold: the full side folds back along Unfold, the half side along Transform (both, if mid-crossfade)
		Toward(Openness, 0.f, Data.CloseTime);
		Toward(HalfProgress, 0.f, Data.HalfCloseTime > 0.f ? Data.HalfCloseTime : Data.HalfOpenTime);
	}
	if (bDebugFreezeOpenness)
	{
		Openness = FMath::Clamp(DebugOpenness, 0.f, 1.f);
	}

	const bool bNowFolded = Openness <= 0.f && HalfProgress <= 0.f;
	if (bHolding)
	{
		BaseState = ETerWingBaseState::HoldOpen;
	}
	else if (Effective == ETerWingPoseTarget::Fold)
	{
		BaseState = bNowFolded ? ETerWingBaseState::Fold : ETerWingBaseState::Closing;
	}
	else if (Effective == ETerWingPoseTarget::Half)
	{
		BaseState = HalfProgress >= 1.f && HalfFullWeight <= 0.f ? ETerWingBaseState::Half : ETerWingBaseState::HalfOpening;
	}
	else
	{
		BaseState = Openness >= 1.f && HalfFullWeight >= 1.f
			? (Effective == ETerWingPoseTarget::Sprint ? ETerWingBaseState::Sprint : ETerWingBaseState::Full) : ETerWingBaseState::Opening;
	}
	bWantOpen = Effective != ETerWingPoseTarget::Fold;
	if (bWantOpen)
	{
		const float SprintTarget = Effective == ETerWingPoseTarget::Sprint ? 1.f : 0.f;
		// before the wing is open at all, jump to the target pose (nothing visible to blend from)
		SprintWeight = Openness <= 0.f ? SprintTarget
			: FMath::FInterpConstantTo(SprintWeight, SprintTarget, DeltaSeconds, 1.f / FMath::Max(Data.StateBlendTime, KINDA_SMALL_NUMBER));
	}
	MurielOpenness = Openness;
}

void UTerWingMurielAnimInstance::UpdateWingPose(const float DeltaSeconds)
{
	// the pose is the AnimGraph's: here only the C++ timing state that the VFX and the weapon fade follow
	const ATerWingActor* Wing = GetWingActor();
	ReadFireRule();
	PoseTarget = Wing ? Wing->PoseState : (bDebugForceState ? DebugState : ETerWingPoseTarget::Fold);
	UpdateBaseState(DeltaSeconds, PoseTarget, Wing && Wing->bCloseImmediately);
	BodyState = Wing ? Wing->BodyState : ETerWingBodyState::Idle;
	BodyWeight = BodyState != ETerWingBodyState::Idle ? GetSlotMontageGlobalWeight(TEXT("DefaultSlot")) : 0.f;
}

void UTerWingMurielAnimInstance::NativeUpdateAnimation(const float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (bSetup)
	{
		UpdateVfx();
		UpdateWeaponFade(DeltaSeconds);
	}
}

void UTerWingMurielAnimInstance::SetWeaponVisibility(const float Visibility)
{
	const AActor* Owner = GetWingCharacter();
	if (UTerWeaponPresentationComponent* Weapons = Owner ? Owner->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr)
	{
		// the weapons seated on the wing mount anchors use the sheath dissolve (same path as the tail sheath)
		Weapons->SetSheathVisibility(Visibility);
	}
}

void UTerWingMurielAnimInstance::UpdateWeaponFade(const float DeltaSeconds)
{
	// hidden while the wing is open at all (from the start of the opening until fully folded) or a body clip plays
	const bool bHide = GetMotionData().bFadeWeapons && (bWantOpen || Openness > 0.01f || HalfProgress > 0.01f
		|| BodyState != ETerWingBodyState::Idle || BodyWeight > 0.f);
	WeaponVisibility = FMath::FInterpConstantTo(WeaponVisibility, bHide ? 0.f : 1.f, DeltaSeconds, 1.f / FMath::Max(GetMotionData().WeaponFadeTime, KINDA_SMALL_NUMBER));
	if (WeaponVisibility < 1.f || bWeaponFadeApplied)
	{
		SetWeaponVisibility(WeaponVisibility);  // safe every tick; at 1 once more to hand the weapons back
		bWeaponFadeApplied = WeaponVisibility < 1.f;
	}
}

void UTerWingMurielAnimInstance::NativeUninitializeAnimation()
{
	DestroyAllVfx();
	if (bWeaponFadeApplied)
	{
		SetWeaponVisibility(1.f);
		bWeaponFadeApplied = false;
	}
	WeaponVisibility = 1.f;
	Super::NativeUninitializeAnimation();
}

bool UTerWingMurielAnimInstance::CanSpawnVfx() const
{
	const USkeletalMeshComponent* Comp = GetSkelMeshComponent();
	const UWorld* World = Comp ? Comp->GetWorld() : nullptr;
	return GetMotionData().bEnableVfx && World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer;
}

void UTerWingMurielAnimInstance::GatherFxPoints()
{
	// the points are construction-script components of the wing actor: they may not exist yet when this instance initializes
	FxPoints.Reset();
	if (const AActor* Wing = GetOwningActor())
	{
		TArray<UTerWingFxPointComponent*> Points;
		Wing->GetComponents(Points);
		for (UTerWingFxPointComponent* Point : Points)
		{
			FxPoints.Add(Point);
		}
	}
	if (FxPoints.IsEmpty() && !bWarnedNoFxPoints && CanSpawnVfx())
	{
		UE_LOG(LogTerWingMuriel, Warning, TEXT("%s: no UTerWingFxPointComponent on %s: blade VFX have nowhere to play"),
			*GetNameSafe(GetClass()), *GetNameSafe(GetOwningActor()));
		bWarnedNoFxPoints = true;
	}
}

UNiagaraComponent* UTerWingMurielAnimInstance::SpawnAtPoint(UNiagaraSystem* Template, UTerWingFxPointComponent* Point)
{
	if (!Template || !Point)
	{
		return nullptr;
	}
	// the point carries the blade's place, direction and size (the mesh particles of the blade glow match the blades)
	UNiagaraComponent* P = UNiagaraFunctionLibrary::SpawnSystemAttached(Template, Point, NAME_None, FVector::ZeroVector,
		FRotator::ZeroRotator, FVector(1.f), EAttachLocation::SnapToTargetIncludingScale, /*bAutoDestroy*/ true, ENCPoolMethod::None);
	if (P)
	{
		AllComps.Add(P);
		++SpawnedFxTotal;
	}
	return P;
}

void UTerWingMurielAnimInstance::SpawnOnBlades(UNiagaraSystem* Large, UNiagaraSystem* Small, TArray<TObjectPtr<UNiagaraComponent>>* Keep)
{
	if (FxPoints.IsEmpty() || !FxPoints[0].IsValid())
	{
		GatherFxPoints();
	}
	for (const TWeakObjectPtr<UTerWingFxPointComponent>& Weak : FxPoints)
	{
		UTerWingFxPointComponent* Point = Weak.Get();
		if (UNiagaraComponent* P = Point ? SpawnAtPoint(Point->bLargeBlade ? Large : Small, Point) : nullptr)
		{
			if (Keep)
			{
				Keep->Add(P);
			}
		}
	}
}

void UTerWingMurielAnimInstance::SpawnTrails()
{
	// a ribbon follows each blade FX point (the Niagara port of the Cascade AnimTrail between the blade sockets)
	if (FxPoints.IsEmpty() || !FxPoints[0].IsValid())
	{
		GatherFxPoints();
	}
	for (const TWeakObjectPtr<UTerWingFxPointComponent>& Weak : FxPoints)
	{
		if (UNiagaraComponent* P = SpawnAtPoint(LoadedTrail, Weak.Get()))
		{
			TrailComps.Add(P);
		}
	}
}

void UTerWingMurielAnimInstance::StopGroup(TArray<TObjectPtr<UNiagaraComponent>>& Group)
{
	for (UNiagaraComponent* P : Group)
	{
		if (IsValid(P))
		{
			P->Deactivate();  // bAutoDestroy: the component goes once its particles are gone
		}
	}
	Group.Reset();
}

void UTerWingMurielAnimInstance::DestroyAllVfx()
{
	// NativeUninitializeAnimation (component unregistered: part swap / clear): a looping system would otherwise be handed
	// up the attach chain to the body and keep playing there
	for (const TWeakObjectPtr<UNiagaraComponent>& Weak : AllComps)
	{
		if (UNiagaraComponent* P = Weak.Get(); IsValid(P))
		{
			P->DestroyComponent();
		}
	}
	AllComps.Reset();
	ChargingComps.Reset();
	ChargedComps.Reset();
	TravelComps.Reset();
	TrailComps.Reset();
	ActiveFxCount = 0;
	VfxState = ETerWingBodyState::Idle;
	ChargePhase = ETerWingChargePhase::None;
	bTrailsActive = false;
	bTravelActive = false;
}

bool UTerWingMurielAnimInstance::IsChargeCompleteNow()
{
	if (const ATerWingActor* Wing = GetWingActor())
	{
		return Wing->ChargePhase == ETerWingChargePhase::Charged;
	}
	return bDebugChargeComplete;
}

void UTerWingMurielAnimInstance::UpdateVfx()
{
	const ETerWingBodyState Now = BodyState;
	const bool bSpawn = CanSpawnVfx();
	// user 2026-11-30 "날개가 접힐 때는 VFX 재생이 안되야 함": once the base starts folding (no body clip over it), every wing
	// effect goes at once, one-shots included
	const bool bFolding = !bWantOpen && Now == ETerWingBodyState::Idle && BodyWeight <= 0.f && Openness < 1.f;
	if (bFolding && AllComps.Num() > 0)
	{
		DestroyAllVfx();
		bFirePending = false;
	}
	// open enough for wing VFX: the base is (almost) open, or an action montage covers it with at least half weight
	const bool bOpenEnough = !bFolding && (Openness >= GetMotionData().VfxMinOpenness || (Now != ETerWingBodyState::Idle && BodyWeight >= 0.5f));
	if (Now != VfxState)
	{
		if (bSpawn && Now == ETerWingBodyState::Return)
		{
			SpawnOnBlades(LoadedFire, LoadedFireSmall, nullptr);  // one-shot
			bFirePending = false;  // the charged swing's strong attack already has its burst
		}
		VfxState = Now;
	}
	// dash aura: while the dash clip plays and the wing is open
	const bool bWantTravel = Now == ETerWingBodyState::Dash && bOpenEnough;
	if (bWantTravel != bTravelActive)
	{
		if (bWantTravel)
		{
			if (bSpawn)
			{
				SpawnOnBlades(LoadedTravel, LoadedTravelSmall, &TravelComps);
			}
		}
		else
		{
			StopGroup(TravelComps);
		}
		bTravelActive = bWantTravel;
	}
	// strong attack: one blade burst once the wing is open
	if (bFirePending && bOpenEnough && Now == ETerWingBodyState::Idle)
	{
		if (bSpawn)
		{
			SpawnOnBlades(LoadedFire, LoadedFireSmall, nullptr);
		}
		bFirePending = false;
	}

	// charge phases: charging (absorb) -> charged; any exit from Transform stops both groups
	const ETerWingChargePhase Phase = Now != ETerWingBodyState::Transform ? ETerWingChargePhase::None
		: (IsChargeCompleteNow() ? ETerWingChargePhase::Charged : ETerWingChargePhase::Charging);
	if (Phase != ChargePhase)
	{
		if (Phase != ETerWingChargePhase::Charging)
		{
			StopGroup(ChargingComps);
		}
		if (Phase != ETerWingChargePhase::Charged)
		{
			StopGroup(ChargedComps);
		}
		if (bSpawn)
		{
			if (Phase == ETerWingChargePhase::Charging)
			{
				SpawnOnBlades(LoadedChargeUp, LoadedChargeUp, &ChargingComps);
				SpawnOnBlades(LoadedCharging, LoadedCharging, &ChargingComps);
			}
			else if (Phase == ETerWingChargePhase::Charged)
			{
				SpawnOnBlades(LoadedCharged, LoadedChargedSmall, &ChargedComps);
			}
		}
		ChargePhase = Phase;
	}

	// trails: dash or sprint (one set across both)
	const bool bWantTrails = (Now == ETerWingBodyState::Dash || PoseTarget == ETerWingPoseTarget::Sprint) && bOpenEnough;
	if (bWantTrails != bTrailsActive)
	{
		if (bWantTrails)
		{
			if (bSpawn)
			{
				SpawnTrails();
			}
		}
		else
		{
			StopGroup(TrailComps);
		}
		bTrailsActive = bWantTrails;
	}

	int32 Alive = 0;
	AllComps.RemoveAll([&Alive](const TWeakObjectPtr<UNiagaraComponent>& Weak)
	{
		const bool bAlive = Weak.IsValid() && IsValid(Weak.Get());
		Alive += bAlive ? 1 : 0;
		return !bAlive;
	});
	ActiveFxCount = Alive;
}
