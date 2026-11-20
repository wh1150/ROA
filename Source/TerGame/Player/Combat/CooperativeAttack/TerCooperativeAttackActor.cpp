#include "TerCooperativeAttackActor.h"

#include "AbilitySystemGlobals.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "BonePose.h"
#include "Character/TerCharacter.h"
#include "Character/TerPresentationMesh.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/HitResult.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Player/Combat/AttackArea/TerAttackAreaComponent.h"
#include "Player/Combat/CooperativeAttack/TerAnimNotifyState_CoopFollowPlayer.h"
#include "Player/Combat/CooperativeAttack/TerAnimNotifyState_CoopTrail.h"
#include "Player/Combat/CooperativeAttack/TerAnimNotifyState_CoopSurfaceImpact.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeAttackDebugComponent.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeAttackPattern.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeBitActor.h"
#include "TransformMotion/TerFloatingMotionComponent.h"
#include "TransformMotion/TerTransformFollowComponent.h"

ATerCooperativeAttackActor::ATerCooperativeAttackActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("SequenceOrigin"));
	DebugComponent = CreateDefaultSubobject<UTerCooperativeAttackDebugComponent>(TEXT("CooperativeAttackDebug"));
	// Hidden driver for the attack animation; the visible bits copy its bone pose.
	BitRig = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BitRig"));
	BitRig->SetupAttachment(RootComponent);
	BitRig->SetHiddenInGame(true);
	BitRig->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BitRig->SetGenerateOverlapEvents(false);
	BitRig->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	AttackArea = CreateDefaultSubobject<UTerAttackAreaComponent>(TEXT("AttackArea"));
	// The idle anchor follows the player like a stowed weapon. Absolute, so moving this actor never drags it.
	IdleFollow = CreateDefaultSubobject<UTerTransformFollowComponent>(TEXT("IdleFollow"));
	IdleFollow->SetupAttachment(RootComponent);
	IdleFollow->SetUsingAbsoluteLocation(true);
	IdleFollow->SetUsingAbsoluteRotation(true);
	IdleFollow->SetUsingAbsoluteScale(true);
	IdleFloating = CreateDefaultSubobject<UTerFloatingMotionComponent>(TEXT("IdleFloating"));
	IdleFloating->SetupAttachment(IdleFollow);
	IdleAvoidanceShape = CreateDefaultSubobject<USphereComponent>(TEXT("IdleAvoidanceShape"));
	IdleAvoidanceShape->SetupAttachment(IdleFloating);
	IdleAvoidanceShape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	IdleAvoidanceShape->SetGenerateOverlapEvents(false);
	IdleFollowSettings.Avoidance.bEnabled = true;
	IdleFloatingSettings.Amplitude = 5.0f;
	IdleFloatingSettings.FrequencyHz = 0.32f;
	WallObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_WorldStatic));
	GroundObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_WorldStatic));
}

void ATerCooperativeAttackActor::BeginPlay()
{
	Super::BeginPlay();
	if (!GetOwner() || !BitClass || !BitRigMesh)
	{
		Destroy();
		return;
	}
	BitRig->SetSkeletalMeshAsset(BitRigMesh);
	const FReferenceSkeleton& RefSkeleton = BitRigMesh->GetRefSkeleton();
	TArray<FBoneIndexType> TrailRequiredBones;
	for (int32 Index = 0; Index < RefSkeleton.GetNum(); ++Index)
	{
		TrailRequiredBones.Add(static_cast<FBoneIndexType>(Index));
	}
	TrailPoseBones.InitializeTo(TrailRequiredBones, UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::DisallowAll), *BitRigMesh);
	IdlePose.SetNum(TerCooperativeAttack::BitCount);
	for (int32 Index = 0; Index < TerCooperativeAttack::BitCount; ++Index)
	{
		const int32 BoneIndex = RefSkeleton.FindBoneIndex(TerCooperativeAttack::BitBoneNames[Index]);
		if (BoneIndex == INDEX_NONE)
		{
			Destroy();
			return;
		}
		IdlePose[Index] = RefSkeleton.GetRefBonePose()[BoneIndex];
		TrailBoneIndices.Add(TrailPoseBones.MakeCompactPoseIndex(FMeshPoseBoneIndex(BoneIndex)));
	}
	const FVector IdleCenter = IdlePose[1].GetLocation();
	for (const int32 Index : {0, 2})
	{
		const FVector Direction = (IdlePose[Index].GetLocation() - IdleCenter).GetSafeNormal();
		IdlePose[Index].SetLocation(IdleCenter + Direction * IdleBitSpacing);
	}
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 Index = 0; Index < TerCooperativeAttack::BitCount; ++Index)
	{
		ATerCooperativeBitActor* Bit = GetWorld()->SpawnActor<ATerCooperativeBitActor>(BitClass, Params);
		if (!Bit)
		{
			Destroy();
			return;
		}
		Bits.Add(Bit);
		Bit->InitializeBit(Index);
	}
	AActor* Player = GetOwner();
	USkeletalMeshComponent* SocketMesh = TerPresentationMesh::FindWithSocket(Player, IdleTargetSocketName);
	const bool bUseSocket = SocketMesh && !IdleTargetSocketName.IsNone() && SocketMesh->DoesSocketExist(IdleTargetSocketName);
	IdleAvoidanceShape->SetSphereRadius(IdleAvoidanceRadius);
	IdleFollow->SetAvoidanceShape(IdleAvoidanceShape);
	if (!IdleFollow->ConfigureFollow(bUseSocket ? SocketMesh : Player->GetRootComponent(),
		bUseSocket ? IdleTargetSocketName : NAME_None, IdleTargetTransform, IdleFollowSettings) ||
		!IdleFollow->SnapToTarget())
	{
		Destroy();
		return;
	}
	IdleFollow->SetFollowEnabled(true);
	IdleFloating->ConfigureFloatingMotion(IdleFloatingSettings);
	IdleFloating->SetFloatingMotionEnabled(true);
	IdleFloating->AddTickPrerequisiteComponent(IdleFollow);
	// Bits read the idle anchor and the rig pose after both have moved this frame.
	AddTickPrerequisiteComponent(IdleFloating);
	AddTickPrerequisiteComponent(BitRig);
	AttackArea->OnAreaHit.AddDynamic(this, &ThisClass::OnAttackAreaHit);
	WallOffsets.Init(FVector::ZeroVector, TerCooperativeAttack::BitCount);
	FollowLocations.Init(FVector::ZeroVector, TerCooperativeAttack::BitCount);
	FollowVelocities.Init(FVector::ZeroVector, TerCooperativeAttack::BitCount);
	FollowResiduals.Init(FVector::ZeroVector, TerCooperativeAttack::BitCount);
	CurrentPose = IdlePose;
	PreparationPose = IdlePose;
	AttackPose = IdlePose;
	TransitionFromPose = IdlePose;
	CurrentRoot = GetIdleRoot();
	TransitionFromRoot = CurrentRoot;
	FormationFrame = GetPlayerFrame();
	TransitionTime = ReturnToIdleDuration;
	bEntering = EntranceAnimation && EntranceAnimation->GetPlayLength() > 0.0f;
	Tick(0.0f);
	SetActorTickEnabled(true);
}

void ATerCooperativeAttackActor::LoadPatternAnimations(const UTerCooperativeAttackPattern& Pattern)
{
	Pattern.Animation.LoadSynchronous();
	Pattern.PreparationPoseOverride.LoadSynchronous();
}

float ATerCooperativeAttackActor::GetPreparationHoldRemaining() const
{
	if (!GetWorld() || State == ETerCooperativeAttackState::Idle || State == ETerCooperativeAttackState::Returning)
	{
		return 0.0f;
	}
	// The hold starts once the motion ends, so it stays full while attacking.
	if (State == ETerCooperativeAttackState::Attacking)
	{
		return FMath::Max(0.0f, PreparationHoldDuration);
	}
	return static_cast<float>(FMath::Max(0.0,
		LastAttackRequestTime + FMath::Max(0.0f, PreparationHoldDuration) - GetWorld()->GetTimeSeconds()));
}

bool ATerCooperativeAttackActor::CanAcceptRequest() const
{
	// The return blend after an attack can be cut short by the next request.
	return IsValid(GetOwner()) && AreBitsValid() && BitRig->GetSkeletalMeshAsset() &&
		(State != ETerCooperativeAttackState::Attacking || bAttackSequenceFinished);
}

bool ATerCooperativeAttackActor::AreBitsValid() const
{
	if (Bits.Num() != TerCooperativeAttack::BitCount)
	{
		return false;
	}
	for (int32 Index = 0; Index < Bits.Num(); ++Index)
	{
		if (!IsValid(Bits[Index]))
		{
			return false;
		}
	}
	return true;
}

FTransform ATerCooperativeAttackActor::GetPlayerFrame() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const float Yaw = Character ? TerCharacterFacing::GetVisibleFacingYaw(Character) : GetOwner()->GetActorRotation().Yaw;
	return FTransform(FRotator(0.0, Yaw, 0.0), GetOwner()->GetActorLocation());
}

FTransform ATerCooperativeAttackActor::GetAttackOrigin(const UTerCooperativeAttackPattern& Pattern) const
{
	const FTransform Frame = GetPlayerFrame();
	FVector Location = Frame.TransformPosition(Pattern.OriginOffset);
	if (Pattern.bAlignToGround && !GroundObjectTypes.IsEmpty())
	{
		// Trace under the attack origin (the strike area) rather than the player, so steps and slopes ahead count.
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerCooperativeAttackGround), false, GetOwner());
		QueryParams.AddIgnoredActor(this);
		FHitResult Hit;
		const FVector Start = Location + FVector(0.0, 0.0, GroundTraceUp);
		const FVector End = Location + FVector(0.0, 0.0, Pattern.GroundHeight - GroundTraceDown);
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(GroundObjectTypes), QueryParams) &&
			!Hit.bStartPenetrating)
		{
			Location.Z = Hit.ImpactPoint.Z - Pattern.GroundHeight;
		}
	}
	return FTransform(Frame.GetRotation(), Location);
}

FTransform ATerCooperativeAttackActor::GetPreparationOrigin() const
{
	const FTransform Frame = GetPlayerFrame();
	return FTransform(Frame.GetRotation(), Frame.TransformPosition(PreparationOriginOffset));
}

FTransform ATerCooperativeAttackActor::GetIdleRoot() const
{
	const FTransform Anchor = IdleFloating->GetComponentTransform();
	return FTransform(Anchor.GetRotation(), Anchor.GetLocation());
}

const UAnimSequenceBase* ATerCooperativeAttackActor::GetPreparationAnimation(const UTerCooperativeAttackPattern& Pattern) const
{
	if (const UAnimSequenceBase* Override = Pattern.PreparationPoseOverride.Get())
	{
		return Override;
	}
	return PreparationPoseAnimation ? PreparationPoseAnimation.Get() : Pattern.Animation.Get();
}

float ATerCooperativeAttackActor::GetPreparationDuration(const UTerCooperativeAttackPattern& Pattern) const
{
	return FMath::Max(0.0f, Pattern.bOverridePreparationDuration ? Pattern.PreparationDuration : PreparationDuration);
}

float ATerCooperativeAttackActor::GetPassOverLift(const FVector& From, const FVector& To) const
{
	// Lift only paths that would cut through the player; the rest keep their straight line.
	const AActor* Player = GetOwner();
	if (!bPassOverPlayer || !Player)
	{
		return 0.0f;
	}
	const FVector Axis = Player->GetActorLocation();
	const FVector2D A(From - Axis), B(To - Axis);
	const FVector2D Segment = B - A;
	const float T = Segment.IsNearlyZero() ? 0.0f : FMath::Clamp(-FVector2D::DotProduct(A, Segment) / Segment.SizeSquared(), 0.0f, 1.0f);
	if ((A + Segment * T).Size() > PassOverRadius)
	{
		return 0.0f;
	}
	const float MidHeight = FMath::Lerp(From.Z, To.Z, 0.5f) - Axis.Z;
	return FMath::Max(0.0f, PassOverHeight - MidHeight);
}

bool ATerCooperativeAttackActor::SamplePose(const UAnimSequenceBase* Animation, float Time, TArray<FTransform>& OutPose) const
{
	const UAnimMontage* Montage = Cast<UAnimMontage>(Animation);
	const UAnimSequence* Sequence = Cast<UAnimSequence>(Montage ? Montage->GetFirstAnimReference() : Animation);
	const USkeleton* Skeleton = Sequence ? Sequence->GetSkeleton() : nullptr;
	if (!Skeleton)
	{
		return false;
	}
	const FAnimExtractContext Context(static_cast<double>(Time));
	OutPose.SetNum(TerCooperativeAttack::BitCount);
	for (int32 Index = 0; Index < TerCooperativeAttack::BitCount; ++Index)
	{
		const int32 BoneIndex = Skeleton->GetReferenceSkeleton().FindBoneIndex(TerCooperativeAttack::BitBoneNames[Index]);
		if (BoneIndex == INDEX_NONE)
		{
			return false;
		}
		Sequence->GetBoneTransform(OutPose[Index], FSkeletonPoseBoneIndex(BoneIndex), Context, false);
	}
	return true;
}

void ATerCooperativeAttackActor::ReadRigPose(TArray<FTransform>& OutPose) const
{
	OutPose.SetNum(TerCooperativeAttack::BitCount);
	for (int32 Index = 0; Index < TerCooperativeAttack::BitCount; ++Index)
	{
		OutPose[Index] = BitRig->GetSocketTransform(TerCooperativeAttack::BitBoneNames[Index], RTS_Component);
	}
}

void ATerCooperativeAttackActor::BlendPose(const TArray<FTransform>& From, const TArray<FTransform>& To, float Alpha,
	TArray<FTransform>& OutPose)
{
	OutPose.SetNum(TerCooperativeAttack::BitCount);
	for (int32 Index = 0; Index < TerCooperativeAttack::BitCount; ++Index)
	{
		OutPose[Index].Blend(From[Index], To[Index], Alpha);
	}
}

bool ATerCooperativeAttackActor::ShouldAvoidWalls() const
{
	if (!bAvoidWalls || WallObjectTypes.IsEmpty())
	{
		return false;
	}
	// The attack plays exactly as authored; idle has the follow component's own avoidance.
	return State == ETerCooperativeAttackState::Preparing || State == ETerCooperativeAttackState::Ready ||
		State == ETerCooperativeAttackState::Returning || IsReturningFromAttack();
}

FVector ATerCooperativeAttackActor::GetWallCorrection(const FVector& DesiredLocation) const
{
	// Like a spring arm: sweep from the player's body to the bit and stop in front of the first wall.
	const FVector Start = GetOwner()->GetActorLocation();
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerCooperativeAttackWall), false, GetOwner());
	QueryParams.AddIgnoredActor(this);
	FHitResult Hit;
	if (!GetWorld()->SweepSingleByObjectType(Hit, Start, DesiredLocation, FQuat::Identity,
		FCollisionObjectQueryParams(WallObjectTypes), FCollisionShape::MakeSphere(WallProbeRadius), QueryParams) ||
		Hit.bStartPenetrating)
	{
		return FVector::ZeroVector;
	}
	const FVector Direction = (DesiredLocation - Start).GetSafeNormal();
	return Hit.Location - Direction * WallMargin - DesiredLocation;
}

void ATerCooperativeAttackActor::ApplyRig(const FTransform& Root, const TArray<FTransform>& Pose, float DeltaSeconds)
{
	CurrentRoot = Root;
	CurrentPose = Pose;
	const bool bAvoid = ShouldAvoidWalls();
	const bool bReact = ShouldReactToMovement();
	if (bReact && !bFollowActive)
	{
		// Start from where the bits are now so switching the reaction on never pops them.
		for (int32 Index = 0; Index < Bits.Num(); ++Index)
		{
			FollowLocations[Index] = (Pose[Index] * Root).GetLocation();
			FollowVelocities[Index] = FVector::ZeroVector;
		}
	}
	else if (!bReact && bFollowActive)
	{
		// The attack starts from the unlagged rig pose; fade the leftover lag out instead of snapping.
		for (int32 Index = 0; Index < Bits.Num(); ++Index)
		{
			FollowResiduals[Index] = FollowLocations[Index] - (Pose[Index] * Root).GetLocation();
		}
	}
	bFollowActive = bReact;
	for (int32 Index = 0; Index < Bits.Num(); ++Index)
	{
		FTransform Transform = Pose[Index] * Root;
		if (bReact)
		{
			FollowResiduals[Index] = FVector::ZeroVector;
			ApplyMovementReaction(Index, Transform, DeltaSeconds);
		}
		else if (!FollowResiduals[Index].IsNearlyZero(0.1f))
		{
			FollowResiduals[Index] *= FMath::Exp(-20.0f * DeltaSeconds);
			Transform.AddToTranslation(FollowResiduals[Index]);
		}
		const FVector Target = bAvoid ? GetWallCorrection(Transform.GetLocation()) : FVector::ZeroVector;
		// Pull toward the wall at once so a bit never sinks in; ease back out once the way is clear.
		FVector& Offset = WallOffsets[Index];
		Offset = Target.SizeSquared() >= Offset.SizeSquared() ? Target
			: FMath::VInterpTo(Offset, Target, DeltaSeconds, WallRecoverSpeed);
		Transform.AddToTranslation(Offset);
		Bits[Index]->ApplyBitTransform(Transform);
		Bits[Index]->UpdateBladeVisibility(DeltaSeconds);
	}
}

bool ATerCooperativeAttackActor::ShouldReactToMovement() const
{
	// The attack plays exactly as authored; everything around it follows the player with some inertia.
	return bReactToMovement && (State == ETerCooperativeAttackState::Idle || State == ETerCooperativeAttackState::Preparing ||
		State == ETerCooperativeAttackState::Ready || State == ETerCooperativeAttackState::Returning || IsReturningFromAttack());
}

void ATerCooperativeAttackActor::ApplyMovementReaction(const int32 Index, FTransform& Transform, const float DeltaSeconds)
{
	const FVector Target = Transform.GetLocation();
	FVector& Location = FollowLocations[Index];
	FVector& Velocity = FollowVelocities[Index];
	const float Spread = TerCooperativeAttack::BitCount > 1 ? static_cast<float>(Index) / (TerCooperativeAttack::BitCount - 1) : 0.0f;
	const float Stiffness = FMath::Max(1.0f, FollowStiffness * (1.0f - FollowStiffnessSpread * Spread));
	const float Damping = 2.0f * FollowDampingRatio * FMath::Sqrt(Stiffness);
	// Semi-implicit spring toward the slot; sub-steps keep long frames stable.
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaSeconds / 0.02f), 1, 8);
	const float Step = DeltaSeconds / Steps;
	for (int32 StepIndex = 0; StepIndex < Steps; ++StepIndex)
	{
		Velocity += (-(Location - Target) * Stiffness - Velocity * Damping) * Step;
		Location += Velocity * Step;
	}
	FVector Lag = Location - Target;
	if (Lag.Size() > MaxFollowLag * 4.0f)
	{
		// Far jumps (teleports, respawns) snap instead of flying across the level.
		Location = Target;
		Velocity = FVector::ZeroVector;
		Lag = FVector::ZeroVector;
	}
	else if (Lag.Size() > MaxFollowLag)
	{
		Lag = Lag.GetSafeNormal() * MaxFollowLag;
		Location = Target + Lag;
	}
	Transform.SetLocation(Location);
	// Bank toward the travel direction like a hovering drone; the spring velocity already carries starts and turns.
	const FVector Horizontal(Velocity.X, Velocity.Y, 0.0f);
	const float Speed = Horizontal.Size();
	if (Speed > KINDA_SMALL_NUMBER && MaxMovementTilt > 0.0f)
	{
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, Horizontal / Speed);
		const float Angle = FMath::DegreesToRadians(MaxMovementTilt * FMath::Clamp(Speed / TiltFullSpeed, 0.0f, 1.0f));
		Transform.SetRotation(FQuat(Axis, Angle) * Transform.GetRotation());
	}
}

void ATerCooperativeAttackActor::CaptureTransition()
{
	TransitionFromRoot = CurrentRoot;
	TransitionFromPose = CurrentPose;
	TransitionTime = 0.0f;
	bTransitionLiftsValid = false;
}

bool ATerCooperativeAttackActor::PrepareAttack(UTerCooperativeAttackPattern* Pattern, UObject* Requester)
{
	if (!IsValid(Requester))
	{
		return false;
	}
	// Claim future requests without interrupting an attack already in flight.
	RequestOwner = Requester;
	if (GetWorld())
	{
		LastAttackRequestTime = GetWorld()->GetTimeSeconds();
	}
	if (!CanAcceptRequest() || !IsValid(Pattern))
	{
		return false;
	}
	LoadPatternAnimations(*Pattern);
	if (!Pattern->IsUsable() ||
		!SamplePose(GetPreparationAnimation(*Pattern), 0.0f, PreparationPose))
	{
		return false;
	}
	ActivePattern = Pattern;
	BeginPreparation();
	return true;
}

void ATerCooperativeAttackActor::BeginPreparation()
{
	FinishEntrance();
	CaptureTransition();
	// Keep following from where the formation already is when switching patterns mid-preparation.
	if (State == ETerCooperativeAttackState::Idle || State == ETerCooperativeAttackState::Returning)
	{
		FormationFrame = GetPreparationOrigin();
	}
	State = ETerCooperativeAttackState::Preparing;
	for (ATerCooperativeBitActor* Bit : Bits)
	{
		Bit->SetBladeVisible(true);
	}
}

bool ATerCooperativeAttackActor::RequestAttack(UTerCooperativeAttackPattern* Pattern, UObject* Requester)
{
	if (!IsRequestOwner(Requester) || !CanAcceptRequest() || !IsValid(Pattern))
	{
		return false;
	}
	TArray<FTransform> FirstPose;
	TArray<FTransform> PreparedPose;
	LoadPatternAnimations(*Pattern);
	if (!Pattern->IsUsable() ||
		!SamplePose(Pattern->Animation.Get(), 0.0f, FirstPose) ||
		!SamplePose(GetPreparationAnimation(*Pattern), 0.0f, PreparedPose))
	{
		return false;
	}
	ActivePattern = Pattern;
	PreparationPose = PreparedPose;
	AttackPose = FirstPose;
	ActiveAttackBlendIn = FMath::Max(0.0f, Pattern->bOverrideAttackBlendIn ? Pattern->AttackBlendInDuration : AttackBlendInDuration);
	ActiveAttackRequester = Requester;
	FinishEntrance();
	CaptureTransition();
	AttackElapsed = 0.0f;
	for (ATerCooperativeBitActor* Bit : Bits)
	{
		Bit->SetTrailActive(false);
		Bit->SetBladeVisible(true);
	}
	TrailPreviousPosition = -UE_KINDA_SMALL_NUMBER;
	TrailPreviousElapsed = 0.0f;
	TrailPreviousCorrections.SetNumZeroed(TerCooperativeAttack::BitCount);
	for (int32 Index = 0; Index < Bits.Num(); ++Index)
	{
		TrailPreviousCorrections[Index] = Bits[Index]->GetActorLocation() -
			(TransitionFromPose[Index] * TransitionFromRoot).GetLocation();
	}
	SetActorTransform(GetAttackOrigin(*Pattern));
	TrailPreviousRoot = GetActorTransform();
	FormationFrame = GetPreparationOrigin();
	FollowSource.Reset();
	bAttackSequenceFinished = false;
	TrailWindows.Reset();
	SurfaceImpactWindows.Reset();
	uint8 SurfaceImpactMask = 0;
	if (GetNetMode() != NM_DedicatedServer && FApp::CanEverRender())
	{
		for (int32 Index = 0; Index < Bits.Num(); ++Index)
		{
			if (Bits[Index]->CanCheckSurfaceImpact())
			{
				SurfaceImpactMask |= 1 << Index;
			}
		}
	}
	UAnimSequenceBase* Sequence = Pattern->Animation.Get();
	for (const FAnimNotifyEvent& Event : Sequence->Notifies)
	{
		if (const UTerAnimNotifyState_CoopTrail* Trail = Cast<UTerAnimNotifyState_CoopTrail>(Event.NotifyStateClass);
			Trail && Trail->GetBitMask() != 0 && Event.GetEndTriggerTime() > Event.GetTriggerTime())
		{
			TrailWindows.Add({Event.GetTriggerTime(), Event.GetEndTriggerTime(), Trail->GetBitMask()});
		}
		if (const UTerAnimNotifyState_CoopSurfaceImpact* Impact = Cast<UTerAnimNotifyState_CoopSurfaceImpact>(Event.NotifyStateClass);
			Impact && (Impact->GetBitMask() & SurfaceImpactMask) != 0 &&
			FMath::IsFinite(Impact->Radius) && Impact->Radius > 0.0f && Event.GetEndTriggerTime() > Event.GetTriggerTime())
		{
			SurfaceImpactWindows.Add({Event.GetTriggerTime(), Event.GetEndTriggerTime(), Impact->Radius,
				static_cast<uint8>(Impact->GetBitMask() & SurfaceImpactMask)});
		}
	}
	ActivePlayRate = Pattern->PlayRate;
	ActiveAttackDuration = Pattern->GetSequenceDuration() / ActivePlayRate;
	State = ETerCooperativeAttackState::Attacking;
	BitRig->PlayAnimation(Sequence, false);
	BitRig->SetPlayRate(ActivePlayRate);
	return true;
}

void ATerCooperativeAttackActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsValid(GetOwner()) || !AreBitsValid())
	{
		Destroy();
		return;
	}
	// Avoidance keeps the merged slot out of the body; it also runs while merging so the bits gather at the
	// pushed-out slot instead of inside the player. It stays off for the attack and preparation poses.
	IdleFollow->SetAvoidanceActive(State == ETerCooperativeAttackState::Idle || State == ETerCooperativeAttackState::Returning);
	for (ATerCooperativeBitActor* Bit : Bits)
	{
		Bit->BeginTrailFrame();
	}
	if (bEntering)
	{
		TickEntrance(DeltaSeconds);
		return;
	}
	if (State == ETerCooperativeAttackState::Attacking)
	{
		TickAttack(DeltaSeconds);
		if (bAttackSequenceFinished || State != ETerCooperativeAttackState::Attacking)
		{
			UpdateTrails();
		}
		return;
	}
	if ((State == ETerCooperativeAttackState::Preparing || State == ETerCooperativeAttackState::Ready) &&
		GetPreparationHoldRemaining() <= 0.0f)
	{
		BeginReturn();
	}
	TickFormation(DeltaSeconds);
	UpdateTrails();
}

void ATerCooperativeAttackActor::TickEntrance(const float DeltaSeconds)
{
	EntranceElapsed = FMath::Min(EntranceElapsed + DeltaSeconds, EntranceAnimation->GetPlayLength());
	if (!SamplePose(EntranceAnimation, EntranceElapsed, CurrentPose))
	{
		FinishEntrance();
		return;
	}
	const FTransform TargetRoot = GetIdleRoot();
	SetActorTransform(TargetRoot);
	CurrentRoot = TargetRoot;
	for (int32 Index = 0; Index < Bits.Num(); ++Index)
	{
		Bits[Index]->ApplyBitTransform(CurrentPose[Index] * TargetRoot);
	}
	if (EntranceElapsed >= EntranceAnimation->GetPlayLength())
	{
		FinishEntrance();
	}
}

void ATerCooperativeAttackActor::FinishEntrance()
{
	if (!bEntering)
	{
		return;
	}
	bEntering = false;
	const FTransform Root = GetIdleRoot();
	SetActorTransform(Root);
	ApplyRig(Root, IdlePose, 0.0f);
}

void ATerCooperativeAttackActor::TickFormation(float DeltaSeconds)
{
	TransitionTime += DeltaSeconds;
	const bool bPreparing = State == ETerCooperativeAttackState::Preparing || State == ETerCooperativeAttackState::Ready;
	const float Duration = bPreparing && ActivePattern ? GetPreparationDuration(*ActivePattern) : ReturnToIdleDuration;
	const float Alpha = Duration > 0.0f ? FMath::Clamp(TransitionTime / Duration, 0.0f, 1.0f) : 1.0f;
	const bool bTransitionComplete = Alpha >= 1.0f;
	FTransform TargetRoot;
	if (bPreparing)
	{
		FTransform NextFrame;
		NextFrame.Blend(FormationFrame, GetPreparationOrigin(),
			1.0f - FMath::Exp(-FMath::Max(0.01f, PreparationFollowSpeed) * DeltaSeconds));
		FormationFrame = NextFrame;
		TargetRoot = FormationFrame;
	}
	else
	{
		TargetRoot = GetIdleRoot();
	}
	const TArray<FTransform>& TargetPose = bPreparing ? PreparationPose : IdlePose;
	FTransform Root = TargetRoot;
	TArray<FTransform> Pose = TargetPose;
	// Ready floats on the looping preparation animation; assembling, returns and launches use its first frame.
	if (bPreparing && bTransitionComplete && bLoopPreparationPose && PreparationPoseAnimation &&
		ActivePattern && ActivePattern->PreparationPoseOverride.IsNull() && PreparationPoseAnimation->GetPlayLength() > 0.0f)
	{
		const float LoopTime = FMath::Fmod(FMath::Max(0.0f, TransitionTime - Duration), PreparationPoseAnimation->GetPlayLength());
		SamplePose(PreparationPoseAnimation, LoopTime, Pose);
	}
	if (!bTransitionComplete &&
		(State == ETerCooperativeAttackState::Preparing || State == ETerCooperativeAttackState::Returning))
	{
		// Each bit travels straight from where it was to its slot in the target formation; a path that would cut
		// through the player arcs over the head instead. The target keeps moving with the player.
		const float SmoothAlpha = FMath::SmoothStep(0.0f, 1.0f, Alpha);
		if (!bTransitionLiftsValid)
		{
			// Decided once per transition so a moving player never pops the arc on or off midway.
			TransitionLifts.SetNumZeroed(TerCooperativeAttack::BitCount);
			for (int32 Index = 0; Index < TerCooperativeAttack::BitCount; ++Index)
			{
				TransitionLifts[Index] = GetPassOverLift((TransitionFromPose[Index] * TransitionFromRoot).GetLocation(),
					(TargetPose[Index] * TargetRoot).GetLocation());
			}
			bTransitionLiftsValid = true;
		}
		for (int32 Index = 0; Index < TerCooperativeAttack::BitCount; ++Index)
		{
			FTransform World;
			World.Blend(TransitionFromPose[Index] * TransitionFromRoot, TargetPose[Index] * TargetRoot, SmoothAlpha);
			World.AddToTranslation(FVector(0.0, 0.0, TransitionLifts[Index] * FMath::Sin(PI * SmoothAlpha)));
			Pose[Index] = World.GetRelativeTransform(TargetRoot);
		}
	}
	SetActorTransform(Root);
	ApplyRig(Root, Pose, DeltaSeconds);
	if (State == ETerCooperativeAttackState::Preparing && bTransitionComplete)
	{
		State = ETerCooperativeAttackState::Ready;
	}
	else if (State == ETerCooperativeAttackState::Returning && bTransitionComplete)
	{
		State = ETerCooperativeAttackState::Idle;
		for (ATerCooperativeBitActor* Bit : Bits)
		{
			Bit->SetBladeVisible(false);
		}
		ActivePattern = nullptr;
	}
}

void ATerCooperativeAttackActor::TickAttack(float DeltaSeconds)
{
	FTransform NextFrame;
	NextFrame.Blend(FormationFrame, GetPreparationOrigin(),
		1.0f - FMath::Exp(-FMath::Max(0.01f, PreparationFollowSpeed) * DeltaSeconds));
	FormationFrame = NextFrame;
	if (!bAttackSequenceFinished)
	{
		if (const UTerAnimNotifyState_CoopFollowPlayer* Follow = FollowSource.Get())
		{
			UpdateFollowPlayer(*Follow, DeltaSeconds);
		}
		// The last pose read while playing is in the closing hold, so it stays valid after the montage ends.
		const float Position = BitRig->GetPosition();
		if (BitRig->IsPlaying() && Position < ActivePattern->GetSequenceDuration())
		{
			// At position 0 the rig has not evaluated the new animation yet; keep the sampled first pose.
			if (Position > 0.0f)
			{
				ReadRigPose(AttackPose);
			}
		}
		else
		{
			UpdateAttackTrails(ActivePattern->GetSequenceDuration(), AttackElapsed + DeltaSeconds, DeltaSeconds);
			FinishAttackAnimation();
		}
	}
	if (!bAttackSequenceFinished)
	{
		AttackElapsed += DeltaSeconds;
		FTransform Root = GetActorTransform();
		TArray<FTransform> Pose = AttackPose;
		if (ActiveAttackBlendIn > 0.0f && AttackElapsed < ActiveAttackBlendIn)
		{
			const float BlendAlpha = FMath::SmoothStep(0.0f, 1.0f, AttackElapsed / ActiveAttackBlendIn);
			Root.Blend(TransitionFromRoot, GetActorTransform(), BlendAlpha);
			BlendPose(TransitionFromPose, AttackPose, BlendAlpha, Pose);
		}
		ApplyRig(Root, Pose, DeltaSeconds);
		UpdateAttackTrails(BitRig->GetPosition(), AttackElapsed, DeltaSeconds);
		return;
	}
	// After the attack, the pose blends back to the preparation pose while the rig returns to the player.
	TransitionTime += DeltaSeconds;
	const float Time = FMath::Clamp(TransitionTime / FMath::Max(0.01f, ActivePattern->ReturnDuration), 0.0f, 1.0f);
	const float Alpha = ActivePattern->EvaluateReturnAlpha(Time);
	FTransform Root;
	// The start point rides along with the player (dashing away keeps the blend beside them); its rotation stays
	// put so a sudden turn does not swing the formation.
	FTransform ReturnStart = AttackEndRoot;
	ReturnStart.SetLocation(GetOwner()->GetActorLocation() + AttackEndPlayerOffset);
	Root.Blend(ReturnStart, FormationFrame, Alpha);
	TArray<FTransform> Pose;
	BlendPose(AttackPose, PreparationPose, Alpha, Pose);
	SetActorTransform(Root);
	ApplyRig(Root, Pose, DeltaSeconds);
	if (Time >= 1.0f)
	{
		// The preparation hold counts from the end of the whole motion.
		const double Now = GetWorld()->GetTimeSeconds();
		LastAttackRequestTime = FMath::Max(LastAttackRequestTime, Now);
		State = ETerCooperativeAttackState::Ready;
		TransitionTime = GetPreparationDuration(*ActivePattern);
		if (GetPreparationHoldRemaining() <= 0.0f)
		{
			BeginReturn();
		}
	}
}

void ATerCooperativeAttackActor::FinishAttackAnimation()
{
	SurfaceImpactWindows.Reset();
	bAttackSequenceFinished = true;
	AttackEndRoot = CurrentRoot;
	AttackEndPlayerOffset = CurrentRoot.GetLocation() - GetOwner()->GetActorLocation();
	TransitionTime = 0.0f;
	BitRig->Stop();
	AttackArea->EndArea();
	FollowSource.Reset();
}

void ATerCooperativeAttackActor::BeginFollowPlayer(const UTerAnimNotifyState_CoopFollowPlayer& Source)
{
	if (State != ETerCooperativeAttackState::Attacking || bAttackSequenceFinished || !IsValid(GetOwner()))
	{
		return;
	}
	// Keep the current offset so following starts without a jump.
	const FTransform PlayerFrame = GetPlayerFrame();
	FollowSource = &Source;
	FollowRelativeTransform = GetActorTransform().GetRelativeTransform(PlayerFrame);
	FollowLocationOffset = GetActorLocation() - PlayerFrame.GetLocation();
}

void ATerCooperativeAttackActor::EndFollowPlayer(const UTerAnimNotifyState_CoopFollowPlayer& Source)
{
	if (FollowSource.Get() == &Source)
	{
		FollowSource.Reset();
	}
}

void ATerCooperativeAttackActor::UpdateFollowPlayer(const UTerAnimNotifyState_CoopFollowPlayer& Follow, float DeltaSeconds)
{
	const FTransform PlayerFrame = GetPlayerFrame();
	const FTransform Attached = FollowRelativeTransform * PlayerFrame;
	FTransform Target = GetActorTransform();
	if (Follow.bFollowRotation)
	{
		Target.SetRotation(Attached.GetRotation());
	}
	if (Follow.bFollowLocation)
	{
		Target.SetLocation(Follow.bFollowRotation ? Attached.GetLocation() : PlayerFrame.GetLocation() + FollowLocationOffset);
	}
	if (Follow.FollowSpeed > 0.0f)
	{
		FTransform Smoothed;
		Smoothed.Blend(GetActorTransform(), Target, 1.0f - FMath::Exp(-Follow.FollowSpeed * DeltaSeconds));
		Target = Smoothed;
	}
	SetActorTransform(Target);
}

bool ATerCooperativeAttackActor::DispatchHit(UAbilitySystemComponent& AbilitySystem, AActor* Target,
	UPrimitiveComponent* HitComponent, const FVector& Center, ETerHitStopOverride HitStopOverride) const
{
	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = &AbilitySystem;
	Params.AttackSource = TerCombatGameplayTags::AttackSource_Player;
	Params.bHitStop = TerHitStop::Resolve(HitStopOverride, ActivePattern->bHitStop);
	Params.Target = Target;
	FVector ImpactPoint = Target->GetActorLocation();
	if (HitComponent)
	{
		FVector ContactPoint;
		if (HitComponent->GetClosestPointOnCollision(Center, ContactPoint) >= 0.0f)
		{
			ImpactPoint = ContactPoint;
		}
	}
	Params.HitResult = FHitResult(Target, HitComponent, ImpactPoint,
		(Center - Target->GetActorLocation()).GetSafeNormal());
	Params.AttackDirection = GetActorForwardVector();
	Params.FixedDamage = BaseDamage * ActivePattern->DamageMultiplier;
	if (!Bits.IsEmpty() && IsValid(Bits[0]))
	{
		// The area callback has no bit identity; all attacks use the shared bit Blueprint settings.
		Params.HitVFX = Bits[0]->HitVFX;
		Params.AttackVFXActor = Bits[0];
	}
	Params.AttackType = ETerAttackType::Weak;
	Params.bCanBeGuarded = true;
	return FTerCombatHitDispatcher::Dispatch(Params);
}

void ATerCooperativeAttackActor::OnAttackAreaHit(AActor* HitActor, ETerHitStopOverride HitStopOverride)
{
	if (!IsValid(HitActor) || HitActor == GetOwner())
	{
		return;
	}
	if (State != ETerCooperativeAttackState::Attacking || !IsValid(ActivePattern))
	{
#if !UE_BUILD_SHIPPING
		DebugComponent->RecordHit(HitActor, AttackArea->GetLastHitCenter(), ETerCooperativeAttackDebugHit::Ignored);
#endif
		return;
	}
	bool bApplied = false;
	if (UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner()))
	{
		bApplied = DispatchHit(*AbilitySystem, HitActor, Cast<UPrimitiveComponent>(HitActor->GetRootComponent()),
			AttackArea->GetLastHitCenter(), HitStopOverride);
	}
#if !UE_BUILD_SHIPPING
	DebugComponent->RecordHit(HitActor, AttackArea->GetLastHitCenter(),
		bApplied ? ETerCooperativeAttackDebugHit::Applied : ETerCooperativeAttackDebugHit::Rejected);
#endif
}

bool ATerCooperativeAttackActor::SampleTrailPose(const float Time, TArray<FTransform>& OutPose) const
{
	const UAnimSequenceBase* Animation = ActivePattern ? ActivePattern->Animation.Get() : nullptr;
	if (!Animation || !TrailPoseBones.IsValid())
	{
		return false;
	}
	FMemMark Mark(FMemStack::Get());
	FCompactPose Pose;
	Pose.SetBoneContainer(&TrailPoseBones);
	FBlendedCurve Curve;
	Curve.InitFrom(TrailPoseBones);
	UE::Anim::FStackAttributeContainer Attributes;
	FAnimationPoseData PoseData(Pose, Curve, Attributes);
	const FAnimExtractContext Context(static_cast<double>(Time), true);
	if (const UAnimMontage* Montage = Cast<UAnimMontage>(Animation))
	{
		if (Montage->SlotAnimTracks.Num() != 1 || Montage->SlotAnimTracks[0].AnimTrack.IsAdditive())
		{
			return false;
		}
		Montage->SlotAnimTracks[0].AnimTrack.GetAnimationPose(PoseData, Context);
	}
	else
	{
		if (Animation->IsValidAdditive())
		{
			return false;
		}
		Animation->GetAnimationPose(PoseData, Context);
	}
	FCSPose<FCompactPose> ComponentPose;
	ComponentPose.InitPose(MoveTemp(Pose));
	OutPose.SetNum(TerCooperativeAttack::BitCount);
	for (int32 Index = 0; Index < OutPose.Num(); ++Index)
	{
		OutPose[Index] = ComponentPose.GetComponentSpaceTransform(TrailBoneIndices[Index]);
	}
	return true;
}

void ATerCooperativeAttackActor::UpdateAttackTrails(const float Position, const float Elapsed, const float DeltaSeconds)
{
	if ((TrailWindows.IsEmpty() && SurfaceImpactWindows.IsEmpty()) || GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender())
	{
		return;
	}
	const float Interval = 1.0f / FMath::Clamp(TrailSampleRate, 30.0f, 1000.0f);
	const FTransform Root = GetActorTransform();
	TArray<FVector, TInlineAllocator<TerCooperativeAttack::BitCount>> Corrections;
	for (int32 Index = 0; Index < Bits.Num(); ++Index)
	{
		Corrections.Add(Bits[Index]->GetActorLocation() - (CurrentPose[Index] * CurrentRoot).GetLocation());
	}
	// Do not draw across a backwards seek, a teleport, or an unbounded catch-up after a long frame.
	if (Position < TrailPreviousPosition || Position - TrailPreviousPosition > 64.0f * Interval ||
		(IdleFollowSettings.TeleportDistance > 0.0f &&
			FVector::DistSquared(Root.GetLocation(), TrailPreviousRoot.GetLocation()) > FMath::Square(IdleFollowSettings.TeleportDistance)))
	{
		for (ATerCooperativeBitActor* Bit : Bits)
		{
			Bit->SetTrailActive(false);
		}
		TrailPreviousPosition = Position;
		for (FSurfaceImpactWindow& Window : SurfaceImpactWindows)
		{
			Window.SampledBits = 0;
		}
	}
	TArray<float, TInlineAllocator<64>> Times;
	for (const FTrailWindow& Window : TrailWindows)
	{
		if (Window.Start > TrailPreviousPosition && Window.Start <= Position)
		{
			Times.Add(Window.Start);
		}
		if (Window.End > TrailPreviousPosition && Window.End <= Position)
		{
			Times.Add(Window.End);
		}
	}
	const int32 FirstSample = FMath::Max(0, FMath::FloorToInt(TrailPreviousPosition / Interval) + 1);
	for (const FSurfaceImpactWindow& Window : SurfaceImpactWindows)
	{
		if (Window.Start > TrailPreviousPosition && Window.Start <= Position)
		{
			Times.Add(Window.Start);
		}
		if (Window.End > TrailPreviousPosition && Window.End <= Position)
		{
			Times.Add(Window.End);
		}
	}
	for (int32 Sample = FirstSample; Sample * Interval <= Position; ++Sample)
	{
		Times.Add(Sample * Interval);
	}
	Times.Sort();
	float LastTime = -1.0f;
	for (const float Time : Times)
	{
		if (Time == LastTime)
		{
			continue;
		}
		LastTime = Time;
		uint8 Mask = 0;
		uint8 ContinuingMask = 0;
		for (const FTrailWindow& Window : TrailWindows)
		{
			if (Time >= Window.Start && Time <= Window.End)
			{
				Mask |= Window.BitMask;
				if (Time < Window.End)
				{
					ContinuingMask |= Window.BitMask;
				}
			}
		}
		uint8 ImpactMask = 0;
		for (const FSurfaceImpactWindow& Window : SurfaceImpactWindows)
		{
			if (Time >= Window.Start && Time <= Window.End)
			{
				ImpactMask |= Window.BitMask & ~Window.HitBits;
			}
		}
		if ((Mask | ImpactMask) == 0)
		{
			continue;
		}
		if (!SampleTrailPose(Time, TrailSamplePose))
		{
			for (FSurfaceImpactWindow& Window : SurfaceImpactWindows)
			{
				Window.SampledBits = 0;
			}
			for (ATerCooperativeBitActor* Bit : Bits)
			{
				Bit->SetTrailActive(false);
			}
			break;
		}
		const float Alpha = Position > TrailPreviousPosition
			? FMath::Clamp((Time - TrailPreviousPosition) / (Position - TrailPreviousPosition), 0.0f, 1.0f) : 1.0f;
		const float SampleElapsed = FMath::Lerp(TrailPreviousElapsed, Elapsed, Alpha);
		const float BlendAlpha = ActiveAttackBlendIn > 0.0f
			? FMath::SmoothStep(0.0f, 1.0f, SampleElapsed / ActiveAttackBlendIn) : 1.0f;
		FTransform SampleRoot;
		SampleRoot.Blend(TrailPreviousRoot, Root, Alpha);
		if (BlendAlpha < 1.0f)
		{
			SampleRoot.Blend(TransitionFromRoot, SampleRoot, BlendAlpha);
		}
		for (int32 Index = 0; Index < Bits.Num(); ++Index)
		{
			ATerCooperativeBitActor* Bit = Bits[Index];
			Bit->SetTrailActive((Mask & (1 << Index)) != 0);
			if (((Mask | ImpactMask) & (1 << Index)) != 0)
			{
				FTransform Pose = TrailSamplePose[Index];
				if (BlendAlpha < 1.0f)
				{
					Pose.Blend(TransitionFromPose[Index], Pose, BlendAlpha);
				}
				FTransform Transform = Pose * SampleRoot;
				Transform.AddToTranslation(FMath::Lerp(TrailPreviousCorrections[Index], Corrections[Index], Alpha));
				if (Bit->IsTrailActive())
				{
					Bit->AddTrailSample(Transform, (1.0f - Alpha) * FMath::Max(0.0f, DeltaSeconds));
				}
				if ((ImpactMask & (1 << Index)) != 0)
				{
					UpdateSurfaceImpacts(Index, Time, Bit->GetBladeTipPosition(Transform));
				}
			}
			Bit->SetTrailActive((ContinuingMask & (1 << Index)) != 0);
		}
	}
	for (ATerCooperativeBitActor* Bit : Bits)
	{
		Bit->FlushTrailSamples();
	}
	TrailPreviousPosition = Position;
	TrailPreviousRoot = Root;
	TrailPreviousElapsed = Elapsed;
	for (int32 Index = 0; Index < Bits.Num(); ++Index)
	{
		TrailPreviousCorrections[Index] = Corrections[Index];
	}
}

void ATerCooperativeAttackActor::UpdateSurfaceImpacts(const int32 BitIndex, const float Time, const FVector& Tip)
{
	const FCollisionObjectQueryParams ObjectParams(Bits[BitIndex]->SurfaceImpactObjectTypes);
	if (!ObjectParams.IsValid())
	{
		return;
	}
	const uint8 BitMask = 1 << BitIndex;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TerCoopSurfaceImpact), false, GetOwner());
	Params.AddIgnoredActor(this);
	for (FSurfaceImpactWindow& Window : SurfaceImpactWindows)
	{
		if (Time < Window.Start || Time > Window.End || (Window.BitMask & BitMask) == 0 || (Window.HitBits & BitMask) != 0)
		{
			continue;
		}
		const FVector From = (Window.SampledBits & BitMask) != 0 ? Window.PreviousTips[BitIndex] : Tip;
		Window.PreviousTips[BitIndex] = Tip;
		Window.SampledBits |= BitMask;
		FHitResult Hit;
		if (GetWorld()->SweepSingleByObjectType(Hit, From, Tip, FQuat::Identity,
			ObjectParams, FCollisionShape::MakeSphere(Window.Radius), Params))
		{
			if (Hit.bStartPenetrating)
			{
				Hit.ImpactNormal = Hit.Normal.GetSafeNormal();
				Hit.ImpactPoint = Hit.Location + Hit.ImpactNormal * (Hit.PenetrationDepth - Window.Radius);
			}
			if (!Hit.ImpactNormal.IsNearlyZero() && !Hit.ImpactNormal.ContainsNaN() && !Hit.ImpactPoint.ContainsNaN())
			{
				Window.HitBits |= BitMask;
				Bits[BitIndex]->PlaySurfaceImpact(Hit);
			}
		}
	}
}

void ATerCooperativeAttackActor::UpdateTrails()
{
	// Formation motion has no source animation to resample; use the final displayed blade after ApplyRig.
	uint8 Mask = 0;
	if (State == ETerCooperativeAttackState::Preparing && bShowTrailWhilePreparing)
	{
		Mask = 0b111;
	}
	for (int32 Index = 0; Index < Bits.Num(); ++Index)
	{
		if (IsValid(Bits[Index]))
		{
			Bits[Index]->SetTrailActive((Mask & (1 << Index)) != 0);
			if (Bits[Index]->IsTrailActive())
			{
				Bits[Index]->SampleDisplayedTrail();
			}
		}
	}
}

void ATerCooperativeAttackActor::BeginReturn()
{
	CaptureTransition();
	State = ETerCooperativeAttackState::Returning;
}

bool ATerCooperativeAttackActor::IsRequestOwner(const UObject* Requester) const
{
	return IsValid(Requester) && RequestOwner.Get() == Requester;
}

void ATerCooperativeAttackActor::CancelRequests(const UObject* Requester)
{
	const bool bOwnsRequest = IsRequestOwner(Requester);
	const bool bOwnsAttack = IsValid(Requester) && ActiveAttackRequester.Get() == Requester &&
		State == ETerCooperativeAttackState::Attacking;
	if (bOwnsRequest)
	{
		RequestOwner.Reset();
	}
	if (bOwnsAttack)
	{
		SurfaceImpactWindows.Reset();
		BitRig->Stop();
		AttackArea->EndArea();
		FollowSource.Reset();
		ActiveAttackRequester.Reset();
		BeginReturn();
	}
	else if (bOwnsRequest && (State == ETerCooperativeAttackState::Preparing || State == ETerCooperativeAttackState::Ready))
	{
		BeginReturn();
	}
}

void ATerCooperativeAttackActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (ATerCooperativeBitActor* Bit : Bits)
	{
		if (IsValid(Bit))
		{
			Bit->Destroy();
		}
	}
	Super::EndPlay(EndPlayReason);
}
