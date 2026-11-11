#include "Character/BodyPart/TerTailAnimInstance.h"

#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace TerTail
{
	static const FVector Up(0.f, 0.f, 1.f);
	static const FName RootBone(TEXT("root"));
	static const FName PelvisBone(TEXT("pelvis"));
	static const FName SpineBone(TEXT("spine_03"));
	constexpr float TeleportDistance = 200.f;    // cm moved in one update -> reset
	constexpr double MaxUpdateGap = 0.2;         // s without an update (off screen) -> reset
	constexpr float AccelSpikeReject = 6000.f;   // cm/s^2: a frame above this is not fed to the filter
	constexpr float AccelCap = 3000.f;

	float Alpha(float Dt, float Tau)
	{
		return Tau > KINDA_SMALL_NUMBER ? 1.f - FMath::Exp(-Dt / Tau) : 1.f;
	}

	// yaw (deg) of a rotation about +Z: + = X toward Y = turning right in UE
	float TwistZDeg(const FQuat& Q)
	{
		return FMath::RadiansToDegrees(FMath::UnwindRadians(2.f * FMath::Atan2(Q.Z, Q.W)));
	}

	// yaw first (about -Up: + = tip toward the character's right, -X), then pitch in the vertical plane (+ = tip up)
	FVector Apply(const FVector& D, float YawDeg, float PitchDeg, const FVector& Fallback)
	{
		const FVector D1 = FQuat(-Up, FMath::DegreesToRadians(YawDeg)) * D;
		FVector Axis = D1 ^ Up;
		if (Axis.SizeSquared() < 1e-6f)
		{
			Axis = Fallback;
		}
		return FQuat(Axis.GetSafeNormal(), FMath::DegreesToRadians(PitchDeg)) * D1;
	}

	float AzimuthDeg(const FVector& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
	float ElevationDeg(const FVector& D) { return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(D.Z, -1.0, 1.0))); }
}

void UTerTailAnimInstance::InitFromDefinition(const UTerBodyPartDefinition* Definition, USkeletalMeshComponent* InBody)
{
	if (Definition)
	{
		Balance = Definition->Balance;
		Limits = Definition->Limits;
		ChainPrefix = Definition->ChainPrefix;
		KinematicCount = Definition->KinematicCount;
		ParentBone = Definition->ParentBone;
	}
	if (InBody)
	{
		Body = InBody;
	}
	ComputeNeutral();
	bFilterInit = false;
}

void UTerTailAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	if (!Body.IsValid())
	{
		if (const USkeletalMeshComponent* Own = GetSkelMeshComponent())
		{
			Body = Cast<USkeletalMeshComponent>(Own->GetAttachParent());
		}
	}
	ComputeNeutral();
	bFilterInit = false;
}

void UTerTailAnimInstance::ComputeNeutral()
{
	bHaveNeutral = false;
	const USkeletalMeshComponent* Own = GetSkelMeshComponent();
	const USkinnedAsset* Asset = Own ? Own->GetSkinnedAsset() : nullptr;
	if (!Asset)
	{
		return;
	}
	const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
	// the front zone's LAST bone (K-1 -> K): the CR splits FrontRotation over the front bones about one axis, so
	// exactly that bone's direction turns by the full angle (the 00 -> K chord turns ~65 %, measured in PIE)
	const int32 K = FMath::Max(KinematicCount, 1);
	const int32 I0 = Ref.FindBoneIndex(*FString::Printf(TEXT("%s%02d"), *ChainPrefix, K - 1));
	const int32 IK = Ref.FindBoneIndex(*FString::Printf(TEXT("%s%02d"), *ChainPrefix, K));
	// the follow direction turns with the tail's parent bone (spine_02 for a lower-back tail), pelvis as fallback
	int32 IPelvis = ParentBone.IsNone() ? INDEX_NONE : Ref.FindBoneIndex(ParentBone);
	FollowBone = ParentBone;
	if (IPelvis == INDEX_NONE)
	{
		if (!ParentBone.IsNone() && ParentBone != TerTail::PelvisBone)
		{
			UE_LOG(LogTemp, Warning, TEXT("TerTailAnimInstance: parent bone %s not in %s, following pelvis"),
				*ParentBone.ToString(), *Asset->GetName());
		}
		IPelvis = Ref.FindBoneIndex(TerTail::PelvisBone);
		FollowBone = TerTail::PelvisBone;
	}
	if (I0 == INDEX_NONE || IK == INDEX_NONE || IPelvis == INDEX_NONE)
	{
		return;
	}
	const FVector P0 = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, I0).GetLocation();
	const FVector PK = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, IK).GetLocation();
	NeutralRef = (PK - P0).GetSafeNormal();
	PelvisRefCS = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, IPelvis).GetRotation();
	bHaveNeutral = !NeutralRef.IsNearlyZero();
}

void UTerTailAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (LastGameUpdateTime >= 0.0 && Now - LastGameUpdateTime > TerTail::MaxUpdateGap)
	{
		bResetFromGameThread = true;  // back on screen after skipped updates
	}
	LastGameUpdateTime = Now;
	if (bRequestPhysicsReset)
	{
		bRequestPhysicsReset = false;
		ResetDynamics(ETeleportType::ResetPhysics);
	}
	USkeletalMeshComponent* B = Body.Get();
	if (!B || !bHaveNeutral)
	{
		bHaveInput = false;
		return;
	}
	BodyLocation = B->GetComponentLocation();
	BodyQuat = B->GetComponentQuat();
	const int32 IRoot = B->GetBoneIndex(TerTail::RootBone);
	const int32 IPelvis = B->GetBoneIndex(TerTail::PelvisBone);
	const int32 IFollow = B->GetBoneIndex(FollowBone);
	const int32 ISpine = B->GetBoneIndex(TerTail::SpineBone);
	if (IPelvis == INDEX_NONE || ISpine == INDEX_NONE || IFollow == INDEX_NONE)
	{
		bHaveInput = false;
		return;
	}
	RootYawDeg = 0.f;
	if (IRoot != INDEX_NONE && B->GetSkinnedAsset())
	{
		const FQuat RootRef = FAnimationRuntime::GetComponentSpaceTransformRefPose(B->GetSkinnedAsset()->GetRefSkeleton(), IRoot).GetRotation();
		const FQuat RootNow = B->GetBoneTransform(IRoot, FTransform::Identity).GetRotation();
		RootYawDeg = TerTail::TwistZDeg(RootNow * RootRef.Inverse());
	}
	PelvisCS = B->GetBoneTransform(IFollow, FTransform::Identity).GetRotation();
	PelvisPos = B->GetBoneTransform(IPelvis, FTransform::Identity).GetLocation();
	SpinePos = B->GetBoneTransform(ISpine, FTransform::Identity).GetLocation();
	bFalling = false;
	HorizontalSpeed = 0.f;
	if (const ACharacter* Character = Cast<ACharacter>(TryGetPawnOwner()))
	{
		HorizontalSpeed = Character->GetVelocity().Size2D();
		if (const UCharacterMovementComponent* Move = Character->GetCharacterMovement())
		{
			bFalling = Move->IsFalling();
		}
	}
	bHaveInput = true;
}

void UTerTailAnimInstance::ResetFilters()
{
	PrevLocation = BodyLocation;
	PrevBodyQuat = BodyQuat;
	PrevRootYawDeg = RootYawDeg;
	PrevVelocity = FVector::ZeroVector;
	bHavePrevVelocity = false;
	AccelFiltered = FVector2D::ZeroVector;
	YawRateDeg = 0.f;
	const FVector Lean = (SpinePos - PelvisPos).GetSafeNormal();
	const FVector F = FQuat(TerTail::Up, FMath::DegreesToRadians(RootYawDeg)) * FVector(0.f, 1.f, 0.f);
	LeanBaselineDeg = FMath::RadiansToDegrees(FMath::Atan2(Lean | F, Lean | TerTail::Up));
	PitchFiltered = 0.f;
	YawFiltered = 0.f;
	LandTimer = 0.f;
	bWasFalling = bFalling;
	AirAlpha = bFalling ? 1.f : 0.f;
	bFilterInit = true;
}

void UTerTailAnimInstance::NativeThreadSafeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeThreadSafeUpdateAnimation(DeltaSeconds);
	if (!bHaveInput || DeltaSeconds <= 0.f)
	{
		return;
	}
	++UpdateCount;
	const float Dt = DeltaSeconds;
	const bool bWasInit = bFilterInit;
	if (!bFilterInit || bResetFromGameThread || FVector::Dist(BodyLocation, PrevLocation) > TerTail::TeleportDistance)
	{
		ResetFilters();
		bResetFromGameThread = false;
		if (bWasInit)
		{
			bRequestPhysicsReset = true;
			++ResetCount;
		}
	}

	// heading frame (component space and world)
	const FQuat HeadingCS(TerTail::Up, FMath::DegreesToRadians(RootYawDeg));
	const FVector FwdCS = HeadingCS * FVector(0.f, 1.f, 0.f);
	const FVector RightCS = HeadingCS * FVector(-1.f, 0.f, 0.f);
	const FVector FwdW = BodyQuat * FwdCS;
	const FVector RightW = BodyQuat * RightCS;

	// horizontal acceleration from the mesh position's second difference
	FVector Velocity = (BodyLocation - PrevLocation) / Dt;
	Velocity.Z = 0.f;
	const float AccelAlpha = TerTail::Alpha(Dt, Balance.AccelFilterTime);
	if (bHavePrevVelocity)
	{
		const FVector Accel = (Velocity - PrevVelocity) / Dt;
		if (Accel.Size() <= TerTail::AccelSpikeReject)
		{
			const FVector Capped = Accel.GetClampedToMaxSize(TerTail::AccelCap);
			AccelFiltered += (FVector2D(Capped | FwdW, Capped | RightW) - AccelFiltered) * AccelAlpha;
		}
	}
	PrevVelocity = Velocity;
	bHavePrevVelocity = true;
	PrevLocation = BodyLocation;
	AccelForward = AccelFiltered.X;
	AccelRight = AccelFiltered.Y;

	// yaw rate: mesh rotation delta + in-place root yaw delta (+ = turning right)
	FQuat Delta = BodyQuat * PrevBodyQuat.Inverse();
	Delta.Normalize();
	const float YawDelta = TerTail::TwistZDeg(Delta) + FMath::FindDeltaAngleDegrees(PrevRootYawDeg, RootYawDeg);
	PrevBodyQuat = BodyQuat;
	PrevRootYawDeg = RootYawDeg;
	YawRateDeg += (YawDelta / Dt - YawRateDeg) * AccelAlpha;

	// lean change: pelvis -> spine_03 direction, forward angle minus a slow baseline
	const FVector Lean = (SpinePos - PelvisPos).GetSafeNormal();
	const float LeanDeg = FMath::RadiansToDegrees(FMath::Atan2(Lean | FwdCS, Lean | TerTail::Up));
	LeanBaselineDeg += (LeanDeg - LeanBaselineDeg) * TerTail::Alpha(Dt, Balance.LeanBaselineTime);
	LeanDeltaDeg = LeanDeg - LeanBaselineDeg;

	// air / landing
	AirAlpha = FMath::Clamp(AirAlpha + (bFalling ? 1.f : -1.f) * Dt / FMath::Max(Balance.AirBlendTime, 0.01f), 0.f, 1.f);
	if (bWasFalling && !bFalling)
	{
		LandTimer = Balance.LandDecayTime;
	}
	bWasFalling = bFalling;
	LandTimer = FMath::Max(0.f, LandTimer - Dt);
	LandAlpha = Balance.LandDecayTime > 0.f ? LandTimer / Balance.LandDecayTime : 0.f;

	// directions: absolute neutral in the heading frame, pelvis-following, and their blend (design 4.1)
	const FVector DAbs = HeadingCS * NeutralRef;
	const FVector DFollow = ((PelvisCS * PelvisRefCS.Inverse()) * NeutralRef).GetSafeNormal();
	const FVector DBase = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(DAbs, DFollow), Balance.BaseFollowPelvis) * DAbs;
	PelvisPitchDeltaDeg = TerTail::ElevationDeg(DFollow) - TerTail::ElevationDeg(NeutralRef);

	SpeedLiftNowDeg = Balance.SpeedLiftDeg * FMath::Clamp(HorizontalSpeed / 450.f, 0.f, 1.f);
	float PitchDev, YawDev;
	if (bOverride)
	{
		PitchDev = OverridePitch;
		YawDev = OverrideYaw;
		PitchFiltered = PitchDev;
		YawFiltered = YawDev;
	}
	else
	{
		const float Pitch = Balance.AccelWeight * AccelFiltered.X / 100.f + Balance.LeanWeight * LeanDeltaDeg
			+ AirAlpha * Balance.AirPitch + LandAlpha * Balance.LandPitch
			+ SpeedLiftNowDeg;
		const float Yaw = -Balance.AccelWeight * AccelFiltered.Y / 100.f - Balance.TurnWeight * YawRateDeg;
		const FVector DTarget = TerTail::Apply(DBase, Yaw, Pitch, RightCS);
		// deviation from the pelvis-following direction (the body colliders move with the pelvis), elliptical cone clamp
		YawDev = -FMath::FindDeltaAngleDegrees(TerTail::AzimuthDeg(DFollow), TerTail::AzimuthDeg(DTarget));
		PitchDev = TerTail::ElevationDeg(DTarget) - TerTail::ElevationDeg(DFollow);
		const float PMax = FMath::Max(PitchDev >= 0.f ? Limits.MaxUpDeg : Limits.MaxDownDeg, 0.1f);
		const float YMax = FMath::Max(Limits.MaxSideDeg, 0.1f);
		const float R = FMath::Square(PitchDev / PMax) + FMath::Square(YawDev / YMax);
		if (R > 1.f)
		{
			const float S = 1.f / FMath::Sqrt(R);
			PitchDev *= S;
			YawDev *= S;
		}
		const float OutAlpha = TerTail::Alpha(Dt, Balance.OutputFilterTime);
		PitchFiltered += (PitchDev - PitchFiltered) * OutAlpha;
		YawFiltered += (YawDev - YawFiltered) * OutAlpha;
	}
	OutPitch = PitchFiltered;
	OutYaw = YawFiltered;
	const FVector DFinal = TerTail::Apply(DFollow, YawFiltered, PitchFiltered, RightCS).GetSafeNormal();
	NeutralDirection = DAbs;
	FollowDirection = DFollow;
	TargetDirection = DFinal;

	FVector Axis;
	float Angle;
	FQuat::FindBetweenNormals(DFollow, DFinal).ToAxisAndAngle(Axis, Angle);
	FrontRotation = Angle > 1e-4f ? Axis.GetSafeNormal() * FMath::RadiansToDegrees(Angle) : FVector::ZeroVector;
}
