#include "Character/BodyPart/TerWingMurielAnimInstance.h"

#include "Character/BodyPart/TerWingActor.h"
#include "Character/BodyPart/TerWingMotionData.h"
#include "GameFramework/Actor.h"
#include "Player/Component/TerWeaponPresentationComponent.h"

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
	Openness = 0.f;
	HalfProgress = 0.f;
	HalfFullWeight = 1.f;
	BaseState = ETerWingBaseState::Fold;
	LastOpenTarget = ETerWingPoseTarget::Full;
	bWasTargetOpen = false;
	HoldTimeRemaining = 0.f;
	SprintWeight = 0.f;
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
	// the pose is the AnimGraph's: here only the C++ timing state the weapon fade follows
	const ATerWingActor* Wing = GetWingActor();
	PoseTarget = Wing ? Wing->PoseState : (bDebugForceState ? DebugState : ETerWingPoseTarget::Fold);
	UpdateBaseState(DeltaSeconds, PoseTarget, Wing && Wing->bCloseImmediately);
	BodyWeight = GetSlotMontageGlobalWeight(TEXT("DefaultSlot"));
}

void UTerWingMurielAnimInstance::NativeUpdateAnimation(const float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (bSetup)
	{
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
	const bool bHide = GetMotionData().bFadeWeapons && (bWantOpen || Openness > 0.01f || HalfProgress > 0.01f || BodyWeight > 0.f);
	WeaponVisibility = FMath::FInterpConstantTo(WeaponVisibility, bHide ? 0.f : 1.f, DeltaSeconds, 1.f / FMath::Max(GetMotionData().WeaponFadeTime, KINDA_SMALL_NUMBER));
	if (WeaponVisibility < 1.f || bWeaponFadeApplied)
	{
		SetWeaponVisibility(WeaponVisibility);  // safe every tick; at 1 once more to hand the weapons back
		bWeaponFadeApplied = WeaponVisibility < 1.f;
	}
}

void UTerWingMurielAnimInstance::NativeUninitializeAnimation()
{
	if (bWeaponFadeApplied)
	{
		SetWeaponVisibility(1.f);
		bWeaponFadeApplied = false;
	}
	WeaponVisibility = 1.f;
	Super::NativeUninitializeAnimation();
}
