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
	WingState = NAME_None;
}

void UTerWingMurielAnimInstance::UpdateWingPose(const float DeltaSeconds)
{
	// the pose is the AnimGraph's: here only the target it reads and the state the weapon fade follows
	const ATerWingActor* Wing = GetWingActor();
	PoseTarget = Wing ? Wing->PoseState : (bDebugForceState ? DebugState : ETerWingPoseTarget::Fold);
	bWantOpen = PoseTarget != ETerWingPoseTarget::Fold;
	static const FName MachineName(TEXT("Wing State Machine"));
	const int32 Machine = GetStateMachineIndex(MachineName);
	WingState = Machine != INDEX_NONE ? GetCurrentStateName(Machine) : NAME_None;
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
	// hidden while the wing is open at all (from the open request until the state machine is back in Fold) or a montage plays;
	// without the state machine only the target decides
	static const FName FoldState(TEXT("Fold"));
	const bool bFolded = WingState.IsNone() || WingState == FoldState;
	const bool bHide = GetMotionData().bFadeWeapons && (bWantOpen || !bFolded || BodyWeight > 0.f);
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
